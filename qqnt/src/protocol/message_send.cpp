module deepsuki.qqnt.protocol.message_codec;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {

namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::ProtoWireType;
using proto_fields::visitFields;
namespace Wire = proto_fields::Wire;

}  // namespace

std::vector<std::vector<std::uint8_t>> encodeSegmentElems(const MessageSegment& segment, bool isGroup) {
    if (!segment.preparedElems.empty()) {
        return segment.preparedElems;
    }
    std::vector<std::vector<std::uint8_t>> out;

    switch (segment.kind) {
        case SegmentKind::Text: {
            ProtoWriter elem;
            elem.nestedField(
                1,
                [&](ProtoWriter& text) {
                    text.stringFieldAlways(1, segment.text);
                },
                true);
            out.push_back(elem.take());
            break;
        }
        case SegmentKind::Mention: {
            ProtoWriter resv;
            resv.varintField(3, segment.mentionAll ? 1U : 2U);
            resv.varintField(4, segment.mentionAll ? 0ULL : segment.targetUin);
            resv.varintField(5, 0);
            if (!segment.mentionAll && !segment.targetUid.empty()) {
                resv.stringField(9, segment.targetUid);
            }

            std::string display = segment.text;
            if (display.empty()) {
                display = segment.mentionAll ? "@全体成员" : ("@" + std::to_string(segment.targetUin));
            }

            ProtoWriter elem;
            elem.nestedField(
                1,
                [&](ProtoWriter& text) {
                    text.stringFieldAlways(1, display);
                    text.bytesField(12, resv.data());
                },
                true);
            out.push_back(elem.take());
            break;
        }
        case SegmentKind::Face: {
            if (segment.isEmojiFace) {
                ProtoWriter inner;
                const std::uint32_t svcType = segment.isLargeFace ? 37U : 33U;
                const std::uint32_t fieldNum = segment.isLargeFace ? 3U : 1U;
                inner.varintField(fieldNum, segment.faceId);

                ProtoWriter elem;
                elem.nestedField(
                    53,
                    [&](ProtoWriter& common) {
                        common.varintField(1, svcType);
                        common.bytesField(2, inner.data());
                        common.varintField(3, segment.isLargeFace ? 37U : 33U);
                    },
                    true);
                out.push_back(elem.take());
            } else {
                ProtoWriter elem;
                elem.nestedField(
                    2,
                    [&](ProtoWriter& face) {
                        face.varintField(1, segment.faceId);
                    },
                    true);
                out.push_back(elem.take());
            }
            break;
        }
        case SegmentKind::Dice:
        case SegmentKind::Rps: {
            if (!segment.rawElem.empty()) {
                out.push_back(segment.rawElem);
                break;
            }
            // Verified against QQ emoji_config.json (358->stickerId 33, 359->stickerId 34,
            // aniStickerPackId "1", aniStickerType 2) and acidify QBigFaceExtra.kt (servtype 37).
            const bool isDice = segment.kind == SegmentKind::Dice;
            const std::uint32_t qsid = isDice ? 358U : 359U;
            const std::string_view stickerId = isDice ? "33" : "34";
            const std::string_view text = isDice ? "/骰子" : "/包剪锤";
            const std::uint32_t maxResult = isDice ? 6U : 3U;

            ProtoWriter qface;
            qface.stringField(1, "1");
            qface.stringField(2, stickerId);
            qface.varintField(3, qsid);
            qface.varintField(4, 1U);
            qface.varintField(5, 2U);
            if (segment.subType >= 1U && segment.subType <= maxResult) {
                qface.stringField(6, std::to_string(segment.subType));
            }
            qface.stringField(7, text);
            qface.varintField(9, 1U);

            ProtoWriter elem;
            elem.nestedField(
                53,
                [&](ProtoWriter& common) {
                    common.varintField(1, 37U);
                    common.bytesField(2, qface.data());
                    common.varintField(3, 2U);
                },
                true);
            out.push_back(elem.take());
            break;
        }
        case SegmentKind::Reply: {
            ProtoWriter resv;
            resv.varintField(2, 2);
            resv.varintField(3, segment.replyMsgUid);
            if (!segment.replySenderUid.empty()) {
                resv.stringField(6, segment.replySenderUid);
            }

            std::vector<std::uint8_t> previewElemBytes;
            if (!segment.replyPreview.empty()) {
                auto previews = encodeSegmentElems(MessageSegment::makeText(segment.replyPreview), isGroup);
                if (!previews.empty()) {
                    previewElemBytes = std::move(previews.front());
                }
            }

            ProtoWriter srcElem;
            srcElem.nestedField(
                45,
                [&](ProtoWriter& src) {
                    src.varintField(1, segment.replySeq);
                    src.varintField(2, 0);
                    src.varintField(
                        3,
                        segment.replyTime != 0
                            ? segment.replyTime
                            : static_cast<std::uint64_t>(std::time(nullptr)));
                    src.varintField(4, 0);
                    if (!previewElemBytes.empty()) {
                        src.bytesField(5, previewElemBytes);
                    }
                    src.bytesField(8, resv.data());
                },
                true);
            out.push_back(srcElem.take());

            if (isGroup && (segment.replySenderUin != 0 || !segment.replySenderUid.empty())) {
                MessageSegment atSeg = MessageSegment::makeMention(segment.replySenderUin, segment.replySenderUid);
                auto atElems = encodeSegmentElems(atSeg, true);
                for (auto& e : atElems) {
                    out.push_back(std::move(e));
                }
            }
            break;
        }
        case SegmentKind::LightApp: {
            auto deflated = codec::zlibDeflate(std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(segment.appPayload.data()),
                segment.appPayload.size()));
            std::vector<std::uint8_t> prefixed;
            prefixed.reserve(1 + deflated.size());
            prefixed.push_back(0x01U);
            prefixed.insert(prefixed.end(), deflated.begin(), deflated.end());

            ProtoWriter elem;
            elem.nestedField(
                51,
                [&](ProtoWriter& la) {
                    la.bytesField(1, prefixed);
                },
                true);
            out.push_back(elem.take());
            break;
        }
        case SegmentKind::MarketFace: {
            ProtoWriter elem;
            elem.nestedField(
                6,
                [&](ProtoWriter& face) {
                    face.stringField(1, segment.summary.empty() ? "[表情]" : segment.summary);
                    if (auto id = parseHex(segment.fileId); id.has_value()) {
                        face.bytesField(4, *id);
                    } else if (!segment.fileId.empty()) {
                        face.bytesField(
                            4,
                            std::span<const std::uint8_t>(
                                reinterpret_cast<const std::uint8_t*>(segment.fileId.data()),
                                segment.fileId.size()));
                    }
                    face.varintFieldIfNonZero(5, segment.packageId);
                    face.stringField(7, segment.key);
                    face.varintFieldIfNonZero(10, segment.width);
                    face.varintFieldIfNonZero(11, segment.height);
                },
                true);
            out.push_back(elem.take());
            break;
        }
        case SegmentKind::Image:
        case SegmentKind::Record:
        case SegmentKind::Video:
        case SegmentKind::File:
        case SegmentKind::Forward:
        case SegmentKind::Poke:
        case SegmentKind::Raw: {
            if (!segment.rawElem.empty()) {
                out.push_back(segment.rawElem);
            }
            break;
        }
        default: {
            if (!segment.rawElem.empty()) {
                out.push_back(segment.rawElem);
            }
            break;
        }
    }

    return out;
}

std::vector<std::uint8_t> buildSendMsgRequest(
    const OutboundMessageTarget& target,
    std::span<const MessageSegment> segments,
    std::uint64_t clientSequence,
    std::uint32_t random) {
    const bool isGroup = (target.chatType == ChatType::Group);

    ProtoWriter req;
    req.nestedField(
        1,
        [&](ProtoWriter& rh) {
            if (isGroup) {
                rh.nestedField(
                    2,
                    [&](ProtoWriter& grp) {
                        grp.varintField(1, target.groupUin);
                    },
                    true);
            } else {
                rh.nestedField(
                    1,
                    [&](ProtoWriter& c2c) {
                        c2c.varintField(1, target.peerUin);
                        c2c.stringField(2, target.peerUid);
                    },
                    true);
            }
        },
        true);

    req.nestedField(
        2,
        [](ProtoWriter& ch) {
            ch.varintField(1, 1);
            ch.varintField(2, 0);
            ch.varintField(3, 0);
            ch.varintField(4, 0);
        },
        true);

    req.nestedField(
        3,
        [&](ProtoWriter& body) {
            ProtoWriter rt;
            std::size_t recordCount = 0;
            std::span<const std::uint8_t> voiceCompat;
            for (const auto& seg : segments) {
                if (seg.kind == SegmentKind::Record) {
                    ++recordCount;
                    if (!seg.preparedRichText.empty()) {
                        voiceCompat = seg.preparedRichText;
                    }
                }
                auto encodedElems = encodeSegmentElems(seg, isGroup);
                for (const auto& elemBytes : encodedElems) {
                    rt.messageField(2, elemBytes);
                }
            }
            auto richText = rt.take();
            // Private voice compatQMsg is a serialized RichText (field 4 ptt plus server extensions).
            if (!isGroup && recordCount == 1 && !voiceCompat.empty()) {
                richText.insert(richText.end(), voiceCompat.begin(), voiceCompat.end());
            }
            body.messageField(1, richText);
        },
        true);

    req.varintField(4, clientSequence);
    req.varintField(5, random);
    return req.take();
}

std::expected<SendMessageResult, std::string> parseSendMsgResponse(std::span<const std::uint8_t> payload) {
    if (payload.empty()) {
        return std::unexpected("Empty PbSendMsgResp payload");
    }

    SendMessageResult resp;
    visitFields(payload, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 1 && wt == Wire::Varint) {
            (void)reader.readI32(resp.result);
        } else if (field == 2 && wt == Wire::LengthDelimited) {
            (void)reader.readString(resp.errorMessage);
        } else if (field == 3 && wt == Wire::Varint) {
            (void)reader.readU64(resp.timestamp);
        } else if (field == 10 && wt == Wire::Varint) {
            (void)reader.readU32(resp.messageInfoFlag);
        } else if (field == 11 && wt == Wire::Varint) {
            (void)reader.readU64(resp.sequence);
        } else if (field == 14 && wt == Wire::Varint) {
            (void)reader.readU64(resp.clientSequence);
        } else {
            (void)reader.skipField(wt);
        }
    });

    if (resp.sequence == 0 && resp.clientSequence != 0) {
        resp.sequence = resp.clientSequence;
    } else if (resp.clientSequence == 0 && resp.sequence != 0) {
        resp.clientSequence = resp.sequence;
    }
    return resp;
}

}  // namespace deepsuki::qqnt::protocol
