module deepsuki.qqnt.protocol.message_codec;
import std;
import :element_payloads;
import :picture_url;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol::message_detail {

namespace {

using codec::ProtoReader;
using proto_fields::ProtoWireType;
using proto_fields::visitFields;
namespace Wire = proto_fields::Wire;

void parseImageIndex(std::span<const std::uint8_t> idxSpan, MessageSegment& seg) {
    visitFields(idxSpan, [&](ProtoReader& ir, std::uint32_t infField, ProtoWireType iwt) {
        if (infField == 1 && iwt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> fiSpan;
            if (!ir.readBytes(fiSpan)) {
                return;
            }
            visitFields(fiSpan, [&](ProtoReader& fir, std::uint32_t fif, ProtoWireType fiwt) {
                if (fif == 1 && fiwt == Wire::Varint) {
                    (void)fir.readU64(seg.fileSize);
                } else if (fif == 2 && fiwt == Wire::LengthDelimited) {
                    (void)fir.readString(seg.fileMd5);
                } else if (fif == 3 && fiwt == Wire::LengthDelimited) {
                    (void)fir.readString(seg.fileSha1);
                } else if (fif == 4 && fiwt == Wire::LengthDelimited) {
                    (void)fir.readString(seg.fileName);
                } else if (fif == 6 && fiwt == Wire::Varint) {
                    (void)fir.readU32(seg.width);
                } else if (fif == 7 && fiwt == Wire::Varint) {
                    (void)fir.readU32(seg.height);
                } else {
                    (void)fir.skipField(fiwt);
                }
            });
        } else if (infField == 2 && iwt == Wire::LengthDelimited) {
            (void)ir.readString(seg.fileId);
        } else if (infField == 3 && iwt == Wire::Varint) {
            (void)ir.readU32(seg.storeId);
        } else if (infField == 6 && iwt == Wire::Varint) {
            (void)ir.readU32(seg.subType);
        } else {
            (void)ir.skipField(iwt);
        }
    });
    if (!seg.fileId.empty()) {
        seg.ntv2IndexNode.assign(idxSpan.begin(), idxSpan.end());
    }
}

void parseImageBody(std::span<const std::uint8_t> bodySpan, MessageSegment& seg) {
    visitFields(bodySpan, [&](ProtoReader& br, std::uint32_t bf, ProtoWireType bwt) {
        if (bf == 1 && bwt == Wire::LengthDelimited && seg.ntv2IndexNode.empty()) {
            std::span<const std::uint8_t> idxSpan;
            if (!br.readBytes(idxSpan)) {
                return;
            }
            parseImageIndex(idxSpan, seg);
        } else if (bf == 2 && bwt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> picSpan;
            if (!br.readBytes(picSpan)) {
                return;
            }
            std::string urlPath;
            std::string domain;
            visitFields(picSpan, [&](ProtoReader& pr, std::uint32_t pf, ProtoWireType pwt) {
                if (pf == 1 && pwt == Wire::LengthDelimited) {
                    (void)pr.readString(urlPath);
                } else if (pf == 3 && pwt == Wire::LengthDelimited) {
                    (void)pr.readString(domain);
                } else {
                    (void)pr.skipField(pwt);
                }
            });
            if (!urlPath.empty()) {
                seg.url = toAbsolutePicUrl(urlPath, domain);
            }
        } else {
            (void)br.skipField(bwt);
        }
    });
}

void parseImageExt(std::span<const std::uint8_t> extSpan, MessageSegment& seg) {
    visitFields(extSpan, [&](ProtoReader& er, std::uint32_t ef, ProtoWireType ewt) {
        if (ef == 1 && ewt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> picExtSpan;
            if (!er.readBytes(picExtSpan)) {
                return;
            }
            visitFields(picExtSpan, [&](ProtoReader& per, std::uint32_t pef, ProtoWireType pewt) {
                if (pef == 1 && pewt == Wire::Varint) {
                    (void)per.readU32(seg.subType);
                } else if (pef == 2 && pewt == Wire::LengthDelimited) {
                    (void)per.readString(seg.summary);
                } else {
                    (void)per.skipField(pewt);
                }
            });
        } else {
            (void)er.skipField(ewt);
        }
    });
}

}  // namespace

std::optional<MessageSegment> parseCommonElem(
    std::span<const std::uint8_t> subSpan, std::uint32_t& outCommonServiceType, std::uint32_t& outCommonBusiType) {
    std::vector<std::uint8_t> pbElem;
    visitFields(subSpan, [&](ProtoReader& cr, std::uint32_t cf, ProtoWireType cwt) {
        if (cf == 1 && cwt == Wire::Varint) {
            (void)cr.readU32(outCommonServiceType);
        } else if (cf == 2 && cwt == Wire::LengthDelimited) {
            (void)cr.readBytesVec(pbElem);
        } else if (cf == 3 && cwt == Wire::Varint) {
            (void)cr.readU32(outCommonBusiType);
        } else {
            (void)cr.skipField(cwt);
        }
    });

    if (outCommonServiceType == 3) {
        std::optional<MessageSegment> seg;
        visitFields(pbElem, [&](ProtoReader& fr, std::uint32_t ff, ProtoWireType fwt) {
            if (ff == 1 && fwt == Wire::LengthDelimited && !seg.has_value()) {  // flash_troop_pic
                std::span<const std::uint8_t> picSpan;
                if (fr.readBytes(picSpan)) {
                    seg = parseCustomFace(picSpan);
                }
            } else if (ff == 2 && fwt == Wire::LengthDelimited && !seg.has_value()) {  // flash_c2c_pic
                std::span<const std::uint8_t> picSpan;
                if (fr.readBytes(picSpan)) {
                    seg = parseOfflineImage(picSpan);
                }
            } else {
                (void)fr.skipField(fwt);
            }
        });
        if (seg.has_value()) {
            seg->isFlash = true;
            seg->busiType = outCommonBusiType;
            if (seg->summary.empty() || seg->summary == "[图片]") {
                seg->summary = "[闪照]";
            }
        }
        return seg;
    } else if (outCommonServiceType == 33) {
        std::uint32_t faceId = 0;
        visitFields(pbElem, [&](ProtoReader& fr, std::uint32_t ff, ProtoWireType fwt) {
            if (ff == 1 && fwt == Wire::Varint) {
                (void)fr.readU32(faceId);
            } else {
                (void)fr.skipField(fwt);
            }
        });
        return MessageSegment::makeFace(faceId, false, true);
    } else if (outCommonServiceType == 37) {
        std::uint32_t faceId = 0;
        std::string resultId;
        std::string preview;
        visitFields(pbElem, [&](ProtoReader& fr, std::uint32_t ff, ProtoWireType fwt) {
            if (ff == 3 && fwt == Wire::Varint) {
                (void)fr.readU32(faceId);
            } else if (ff == 6 && fwt == Wire::LengthDelimited) {
                (void)fr.readString(resultId);
            } else if (ff == 7 && fwt == Wire::LengthDelimited) {
                (void)fr.readString(preview);
            } else {
                (void)fr.skipField(fwt);
            }
        });
        std::uint32_t parsedResult = 0;
        if (!resultId.empty()) {
            const auto* end = resultId.data() + resultId.size();
            const auto [ptr, ec] = std::from_chars(resultId.data(), end, parsedResult);
            if (ec != std::errc{} || ptr != end) parsedResult = 0;
        }
        if (faceId == 358U) {
            return MessageSegment::makeDice(parsedResult);
        }
        if (faceId == 359U) {
            return MessageSegment::makeRps(parsedResult);
        }
        return MessageSegment::makeFace(faceId, true, true, std::move(preview));
    } else if (outCommonServiceType == 48 &&
               (outCommonBusiType == 10 || outCommonBusiType == 20 ||
                outCommonBusiType == 11 || outCommonBusiType == 21 ||
                outCommonBusiType == 12 || outCommonBusiType == 22)) {
        MessageSegment seg;
        const bool isVideo = outCommonBusiType == 11 || outCommonBusiType == 21;
        const bool isRecord = outCommonBusiType == 12 || outCommonBusiType == 22;
        seg.kind = isVideo ? SegmentKind::Video : (isRecord ? SegmentKind::Record : SegmentKind::Image);
        seg.busiType = outCommonBusiType;
        visitFields(pbElem, [&](ProtoReader& mr, std::uint32_t mf, ProtoWireType mwt) {
            if (mf == 1 && mwt == Wire::LengthDelimited && seg.fileId.empty()) {
                std::span<const std::uint8_t> bodySpan;
                if (!mr.readBytes(bodySpan)) {
                    return;
                }
                parseImageBody(bodySpan, seg);
            } else if (mf == 2 && mwt == Wire::LengthDelimited) {
                std::span<const std::uint8_t> extSpan;
                if (!mr.readBytes(extSpan)) {
                    return;
                }
                parseImageExt(extSpan, seg);
            } else {
                (void)mr.skipField(mwt);
            }
        });
        if (seg.summary.empty()) {
            seg.summary = isVideo ? "[视频]" : (isRecord ? "[语音]" : "[图片]");
        }
        return seg;
    }
    return std::nullopt;
}

}  // namespace deepsuki::qqnt::protocol::message_detail
