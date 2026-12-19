#include "message_elements.hpp"
#include "message_picture_url.hpp"
#include "message_fields.hpp"

namespace deepsuki::qqnt::protocol::message_detail {

namespace {

void parseImageIndex(std::span<const uint8_t> idxSpan, MessageSegment& seg) {
    visitFields(idxSpan, [&](ProtoReader& ir, uint32_t infField, ProtoWireType iwt) {
        if (infField == 1 && iwt == Wire::LengthDelimited) {
            std::span<const uint8_t> fiSpan;
            if (!ir.readBytes(fiSpan)) {
                return;
            }
            visitFields(fiSpan, [&](ProtoReader& fir, uint32_t fif, ProtoWireType fiwt) {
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

void parseImageBody(std::span<const uint8_t> bodySpan, MessageSegment& seg) {
    visitFields(bodySpan, [&](ProtoReader& br, uint32_t bf, ProtoWireType bwt) {
        if (bf == 1 && bwt == Wire::LengthDelimited && seg.ntv2IndexNode.empty()) {
            std::span<const uint8_t> idxSpan;
            if (!br.readBytes(idxSpan)) {
                return;
            }
            parseImageIndex(idxSpan, seg);
        } else if (bf == 2 && bwt == Wire::LengthDelimited) {
            std::span<const uint8_t> picSpan;
            if (!br.readBytes(picSpan)) {
                return;
            }
            std::string urlPath;
            std::string domain;
            visitFields(picSpan, [&](ProtoReader& pr, uint32_t pf, ProtoWireType pwt) {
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

void parseImageExt(std::span<const uint8_t> extSpan, MessageSegment& seg) {
    visitFields(extSpan, [&](ProtoReader& er, uint32_t ef, ProtoWireType ewt) {
        if (ef == 1 && ewt == Wire::LengthDelimited) {
            std::span<const uint8_t> picExtSpan;
            if (!er.readBytes(picExtSpan)) {
                return;
            }
            visitFields(picExtSpan, [&](ProtoReader& per, uint32_t pef, ProtoWireType pewt) {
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
    std::span<const uint8_t> subSpan, uint32_t& outCommonServiceType, uint32_t& outCommonBusiType) {
    std::vector<uint8_t> pbElem;
    visitFields(subSpan, [&](ProtoReader& cr, uint32_t cf, ProtoWireType cwt) {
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

    if (outCommonServiceType == 33) {
        uint32_t faceId = 0;
        visitFields(pbElem, [&](ProtoReader& fr, uint32_t ff, ProtoWireType fwt) {
            if (ff == 1 && fwt == Wire::Varint) {
                (void)fr.readU32(faceId);
            } else {
                (void)fr.skipField(fwt);
            }
        });
        return MessageSegment::makeFace(faceId, false, true);
    } else if (outCommonServiceType == 37) {
        uint32_t faceId = 0;
        visitFields(pbElem, [&](ProtoReader& fr, uint32_t ff, ProtoWireType fwt) {
            if (ff == 3 && fwt == Wire::Varint) {
                (void)fr.readU32(faceId);
            } else {
                (void)fr.skipField(fwt);
            }
        });
        return MessageSegment::makeFace(faceId, true, true);
    } else if (outCommonServiceType == 48 && (outCommonBusiType == 10 || outCommonBusiType == 20)) {
        MessageSegment seg;
        seg.kind = SegmentKind::Image;
        seg.busiType = outCommonBusiType;
        visitFields(pbElem, [&](ProtoReader& mr, uint32_t mf, ProtoWireType mwt) {
            if (mf == 1 && mwt == Wire::LengthDelimited && seg.fileId.empty()) {
                std::span<const uint8_t> bodySpan;
                if (!mr.readBytes(bodySpan)) {
                    return;
                }
                parseImageBody(bodySpan, seg);
            } else if (mf == 2 && mwt == Wire::LengthDelimited) {
                std::span<const uint8_t> extSpan;
                if (!mr.readBytes(extSpan)) {
                    return;
                }
                parseImageExt(extSpan, seg);
            } else {
                (void)mr.skipField(mwt);
            }
        });
        if (seg.summary.empty()) {
            seg.summary = "[图片]";
        }
        return seg;
    }
    return std::nullopt;
}

}  // namespace deepsuki::qqnt::protocol::message_detail
