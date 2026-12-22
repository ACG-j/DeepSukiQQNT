module deepsuki.qqnt.protocol.message_codec;
import std;
import :byte_strings;
import :element_decode;
import :element_payloads;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol::message_detail {

namespace {

using codec::ProtoReader;
using proto_fields::ProtoWireType;
using proto_fields::visitFields;
namespace Wire = proto_fields::Wire;

void readPackedOrSingleU64(ProtoReader& reader, ProtoWireType wt, std::vector<std::uint64_t>& out) {
    if (wt == Wire::Varint) {
        std::uint64_t v = 0;
        if (reader.readVarint(v)) {
            out.push_back(v);
        }
        return;
    }
    if (wt == Wire::LengthDelimited) {
        std::span<const std::uint8_t> packed;
        if (!reader.readBytes(packed)) {
            return;
        }
        std::size_t pos = 0;
        while (pos < packed.size()) {
            std::uint64_t v = 0;
            unsigned shift = 0;
            while (pos < packed.size()) {
                const std::uint8_t byte = packed[pos++];
                v |= static_cast<std::uint64_t>(byte & 0x7FU) << shift;
                if ((byte & 0x80U) == 0) {
                    break;
                }
                shift += 7;
                if (shift >= 64) {
                    return;
                }
            }
            out.push_back(v);
        }
        return;
    }
    (void)reader.skipField(wt);
}

struct ParsedTextResvAttr {
    std::uint32_t atType{0};
    std::uint64_t atMemberUin{0};
    std::string atMemberUid;
};

ParsedTextResvAttr parseTextResvAttr(std::span<const std::uint8_t> data) {
    ParsedTextResvAttr attr;
    visitFields(data, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (field == 3 && wt == Wire::Varint) {
            (void)reader.readU32(attr.atType);
        } else if (field == 4 && wt == Wire::Varint) {
            (void)reader.readU64(attr.atMemberUin);
        } else if (field == 9 && wt == Wire::LengthDelimited) {
            (void)reader.readString(attr.atMemberUid);
        } else {
            (void)reader.skipField(wt);
        }
    });
    return attr;
}

std::optional<MessageSegment> parseGroupFileTransElem(std::span<const std::uint8_t> subSpan) {
    std::uint32_t elemType = 0;
    std::span<const std::uint8_t> elemValue;
    visitFields(subSpan, [&](ProtoReader& tr, std::uint32_t tf, ProtoWireType twt) {
        if (tf == 1 && twt == Wire::Varint) {
            (void)tr.readU32(elemType);
        } else if (tf == 2 && twt == Wire::LengthDelimited) {
            (void)tr.readBytes(elemValue);
        } else {
            (void)tr.skipField(twt);
        }
    });
    if (elemType != 24 || elemValue.size() < 3) {
        return std::nullopt;
    }
    const std::size_t protoLen =
        (static_cast<std::size_t>(elemValue.at(1)) << 8U) | static_cast<std::size_t>(elemValue.at(2));
    if (protoLen == 0 || 3U + protoLen > elemValue.size()) {
        return std::nullopt;
    }
    MessageSegment seg;
    seg.kind = SegmentKind::File;
    std::string outerName;
    visitFields(elemValue.subspan(3, protoLen), [&](ProtoReader& er, std::uint32_t ef, ProtoWireType ewt) {
        if (ef == 2 && ewt == Wire::LengthDelimited) {
            (void)er.readString(outerName);
        } else if (ef == 7 && ewt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> inner;
            if (!er.readBytes(inner)) return;
            visitFields(inner, [&](ProtoReader& ir, std::uint32_t inf, ProtoWireType iwt) {
                if (inf != 2 || iwt != Wire::LengthDelimited) {
                    (void)ir.skipField(iwt);
                    return;
                }
                std::span<const std::uint8_t> info;
                if (!ir.readBytes(info)) return;
                std::vector<std::uint8_t> md5Bytes;
                visitFields(info, [&](ProtoReader& fr, std::uint32_t ff, ProtoWireType fwt) {
                    if (ff == 1 && fwt == Wire::Varint) (void)fr.readU32(seg.busiType);
                    else if (ff == 2 && fwt == Wire::LengthDelimited) (void)fr.readString(seg.fileId);
                    else if (ff == 3 && fwt == Wire::Varint) (void)fr.readU64(seg.fileSize);
                    else if (ff == 4 && fwt == Wire::LengthDelimited) (void)fr.readString(seg.fileName);
                    else if (ff == 8 && fwt == Wire::LengthDelimited) (void)fr.readBytesVec(md5Bytes);
                    else (void)fr.skipField(fwt);
                });
                if (md5Bytes.size() == 16) {
                    seg.fileMd5 = bytesToHexLower(md5Bytes);
                } else if (!md5Bytes.empty()) {
                    seg.fileMd5 = bytesToUtf8(md5Bytes);
                }
            });
        } else {
            (void)er.skipField(ewt);
        }
    });
    if (seg.fileName.empty()) {
        seg.fileName = std::move(outerName);
    }
    if (seg.fileId.empty()) {
        return std::nullopt;
    }
    return seg;
}

}  // namespace

std::optional<MessageSegment> parseSingleElem(std::span<const std::uint8_t> elemBytes, std::uint32_t& outCommonServiceType, std::uint32_t& outCommonBusiType) {
    outCommonServiceType = 0;
    outCommonBusiType = 0;

    std::optional<MessageSegment> result;
    visitFields(elemBytes, [&](ProtoReader& reader, std::uint32_t field, ProtoWireType wt) {
        if (wt != Wire::LengthDelimited) {
            (void)reader.skipField(wt);
            return;
        }
        std::span<const std::uint8_t> subSpan;
        if (!reader.readBytes(subSpan)) {
            return;
        }

        if (field == 1) {  // Text
            std::string textMsg;
            std::vector<std::uint8_t> attr6Buf;
            std::vector<std::uint8_t> pbReserve;
            visitFields(subSpan, [&](ProtoReader& tr, std::uint32_t tf, ProtoWireType twt) {
                if (tf == 1 && twt == Wire::LengthDelimited) {
                    (void)tr.readString(textMsg);
                } else if (tf == 3 && twt == Wire::LengthDelimited) {
                    (void)tr.readBytesVec(attr6Buf);
                } else if (tf == 12 && twt == Wire::LengthDelimited) {
                    (void)tr.readBytesVec(pbReserve);
                } else {
                    (void)tr.skipField(twt);
                }
            });
            if (!pbReserve.empty()) {
                auto attr = parseTextResvAttr(pbReserve);
                if (attr.atType == 1 || attr.atType == 2) {
                    MessageSegment seg;
                    seg.kind = SegmentKind::Mention;
                    seg.mentionAll = (attr.atType == 1);
                    seg.targetUin = (attr.atType == 1) ? 0 : attr.atMemberUin;
                    seg.targetUid = attr.atMemberUid;
                    seg.text = std::move(textMsg);
                    result = std::move(seg);
                    return;
                }
            }
            if (!textMsg.empty() || !result.has_value()) {
                result = MessageSegment::makeText(std::move(textMsg));
            }
        } else if (field == 2) {  // Face
            std::uint32_t index = 0;
            visitFields(subSpan, [&](ProtoReader& fr, std::uint32_t ff, ProtoWireType fwt) {
                if (ff == 1 && fwt == Wire::Varint) {
                    (void)fr.readU32(index);
                } else {
                    (void)fr.skipField(fwt);
                }
            });
            result = MessageSegment::makeFace(index, false, false);
        } else if (field == 4) {  // NotOnlineImage
            result = parseOfflineImage(subSpan);
        } else if (field == 5) {  // TransElem (group file upload notice)
            if (auto fileSeg = parseGroupFileTransElem(subSpan)) {
                result = std::move(fileSeg);
            }
        } else if (field == 6) {  // MarketFace
            result = parseMarketFace(subSpan);
        } else if (field == 8) {  // CustomFace
            result = parseCustomFace(subSpan);
        } else if (field == 12) {  // RichMsg
            MessageSegment seg;
            seg.kind = SegmentKind::LightApp;
            std::vector<std::uint8_t> raw;
            visitFields(subSpan, [&](ProtoReader& rr, std::uint32_t rf, ProtoWireType rwt) {
                if (rf == 1 && rwt == Wire::LengthDelimited) {
                    (void)rr.readBytesVec(raw);
                } else if (rf == 2 && rwt == Wire::Varint) {
                    (void)rr.readU32(seg.busiType);
                } else {
                    (void)rr.skipField(rwt);
                }
            });
            if (raw.size() > 1 && raw[0] == 0x01U) {
                auto inflated = codec::zlibInflate(std::span<const std::uint8_t>(raw).subspan(1));
                if (inflated.has_value()) {
                    seg.appPayload = bytesToUtf8(*inflated);
                }
            }
            if (seg.appPayload.empty() && !raw.empty()) {
                seg.appPayload = bytesToUtf8(raw);
            }
            result = std::move(seg);
        } else if (field == 19) {  // VideoFile
            result = parseVideo(subSpan);
        } else if (field == 45) {  // SourceMsg
            MessageSegment seg;
            seg.kind = SegmentKind::Reply;
            std::vector<std::uint64_t> origSeqs;
            std::vector<std::vector<std::uint8_t>> previewElems;
            std::vector<std::uint8_t> pbReserve;
            visitFields(subSpan, [&](ProtoReader& sr, std::uint32_t sf, ProtoWireType swt) {
                if (sf == 1) {
                    readPackedOrSingleU64(sr, swt, origSeqs);
                } else if (sf == 2 && swt == Wire::Varint) {
                    (void)sr.readU64(seg.replySenderUin);
                } else if (sf == 3 && swt == Wire::Varint) {
                    (void)sr.readU64(seg.replyTime);
                } else if (sf == 5 && swt == Wire::LengthDelimited) {
                    std::vector<std::uint8_t> nestedElem;
                    if (sr.readBytesVec(nestedElem)) {
                        previewElems.push_back(std::move(nestedElem));
                    }
                } else if (sf == 8 && swt == Wire::LengthDelimited) {
                    (void)sr.readBytesVec(pbReserve);
                } else {
                    (void)sr.skipField(swt);
                }
            });
            if (!origSeqs.empty()) {
                seg.replySeq = origSeqs.front();
            }
            if (!pbReserve.empty()) {
                visitFields(pbReserve, [&](ProtoReader& rr, std::uint32_t rf, ProtoWireType rwt) {
                    if (rf == 3 && rwt == Wire::Varint) {
                        (void)rr.readU64(seg.replyMsgUid);
                    } else if (rf == 6 && rwt == Wire::LengthDelimited) {
                        (void)rr.readString(seg.replySenderUid);
                    } else {
                        (void)rr.skipField(rwt);
                    }
                });
            }
            for (const auto& pe : previewElems) {
                std::uint32_t dummySvc = 0;
                std::uint32_t dummyBusi = 0;
                if (auto sub = parseSingleElem(pe, dummySvc, dummyBusi); sub.has_value()) {
                    if (!sub->text.empty()) {
                        seg.replyPreview += sub->text;
                    }
                }
            }
            result = std::move(seg);
        } else if (field == 51) {  // LightAppElem
            MessageSegment seg;
            seg.kind = SegmentKind::LightApp;
            std::vector<std::uint8_t> bytesData;
            visitFields(subSpan, [&](ProtoReader& lr, std::uint32_t lf, ProtoWireType lwt) {
                if (lf == 1 && lwt == Wire::LengthDelimited) {
                    (void)lr.readBytesVec(bytesData);
                } else {
                    (void)lr.skipField(lwt);
                }
            });
            if (bytesData.size() > 1 && bytesData[0] == 0x01U) {
                auto inflated = codec::zlibInflate(std::span<const std::uint8_t>(bytesData).subspan(1));
                if (inflated.has_value()) {
                    seg.appPayload = bytesToUtf8(*inflated);
                }
            }
            if (seg.appPayload.empty() && !bytesData.empty()) {
                seg.appPayload = bytesToUtf8(bytesData);
            }
            result = std::move(seg);
        } else if (field == 53) {  // CommonElem
            if (auto common = parseCommonElem(subSpan, outCommonServiceType, outCommonBusiType)) {
                result = std::move(common);
            }
        }
    });
    return result;
}

}  // namespace deepsuki::qqnt::protocol::message_detail
