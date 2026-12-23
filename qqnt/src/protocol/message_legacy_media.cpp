module deepsuki.qqnt.protocol.message_codec;
import std;
import :byte_strings;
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

}  // namespace

MessageSegment parseOfflineImage(std::span<const std::uint8_t> subSpan) {
    MessageSegment seg;
    seg.kind = SegmentKind::Image;
    std::vector<std::uint8_t> md5Bytes;
    std::vector<std::uint8_t> filePathBytes;
    std::vector<std::uint8_t> dlPathBytes;
    std::string resId;
    std::string thumbUrl;
    std::string bigUrl;
    std::string origUrl;
    std::uint32_t len = 0;
    visitFields(subSpan, [&](ProtoReader& ir, std::uint32_t infField, ProtoWireType iwt) {
        if (infField == 1 && iwt == Wire::LengthDelimited) {
            (void)ir.readBytesVec(filePathBytes);
        } else if (infField == 2 && iwt == Wire::Varint) {
            (void)ir.readU32(len);
        } else if (infField == 3 && iwt == Wire::LengthDelimited) {
            (void)ir.readBytesVec(dlPathBytes);
        } else if (infField == 7 && iwt == Wire::LengthDelimited) {
            (void)ir.readBytesVec(md5Bytes);
        } else if (infField == 8 && iwt == Wire::Varint) {
            (void)ir.readU32(seg.height);
        } else if (infField == 9 && iwt == Wire::Varint) {
            (void)ir.readU32(seg.width);
        } else if (infField == 10 && iwt == Wire::LengthDelimited) {
            (void)ir.readString(resId);
        } else if (infField == 12 && iwt == Wire::LengthDelimited) {
            (void)ir.readString(thumbUrl);
        } else if (infField == 14 && iwt == Wire::LengthDelimited) {
            (void)ir.readString(bigUrl);
        } else if (infField == 15 && iwt == Wire::LengthDelimited) {
            (void)ir.readString(origUrl);
        } else if (infField == 29 && iwt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> resvSpan;
            if (ir.readBytes(resvSpan)) {
                visitFields(resvSpan, [&](ProtoReader& rr, std::uint32_t rf, ProtoWireType rwt) {
                    if (rf == 1 && rwt == Wire::Varint) {
                        (void)rr.readU32(seg.subType);
                    } else if (rf == 8 && rwt == Wire::LengthDelimited) {
                        (void)rr.readString(seg.summary);
                    } else {
                        (void)rr.skipField(rwt);
                    }
                });
            }
        } else {
            (void)ir.skipField(iwt);
        }
    });
    const std::string dlPath = bytesToUtf8(dlPathBytes);
    seg.fileSize = len;
    seg.fileMd5 = bytesToHexLower(md5Bytes);
    seg.fileName = bytesToUtf8(filePathBytes);
    seg.fileId = !dlPath.empty() ? dlPath
               : (!resId.empty() ? resId : (!seg.fileName.empty() ? seg.fileName : seg.fileMd5));
    if (!origUrl.empty()) {
        seg.url = toAbsolutePicUrl(origUrl, "c2cpicdw.qpic.cn");
    } else if (!bigUrl.empty()) {
        seg.url = toAbsolutePicUrl(bigUrl, "c2cpicdw.qpic.cn");
    } else if (!thumbUrl.empty()) {
        seg.url = toAbsolutePicUrl(thumbUrl, "c2cpicdw.qpic.cn");
    }
    if (seg.url.empty()) {
        const std::string& ref = !dlPath.empty() ? dlPath : resId;
        if (!ref.empty()) {
            if (ref.rfind("http://", 0) == 0 || ref.rfind("https://", 0) == 0) {
                seg.url = ref;
            } else if (ref.rfind("/offpic_new/", 0) == 0) {
                seg.url = "https://c2cpicdw.qpic.cn" + ref;
            } else {
                const std::string stripped = (!ref.empty() && ref.front() == '/') ? ref.substr(1) : ref;
                seg.url = "https://c2cpicdw.qpic.cn/offpic_new/0/" + stripped + "/0?term=2";
            }
        } else if (!md5Bytes.empty()) {
            seg.url = "https://c2cpicdw.qpic.cn/offpic_new/0/0-0-" + bytesToHexUpper(md5Bytes) + "/0?term=2";
        }
    }
    if (seg.summary.empty()) {
        seg.summary = "[图片]";
    }
    return seg;
}

MessageSegment parseMarketFace(std::span<const std::uint8_t> subSpan) {
    MessageSegment seg;
    seg.kind = SegmentKind::MarketFace;
    std::vector<std::uint8_t> faceIdBytes;
    visitFields(subSpan, [&](ProtoReader& mr, std::uint32_t mf, ProtoWireType mwt) {
        if (mf == 1 && mwt == Wire::LengthDelimited) {
            (void)mr.readString(seg.summary);
        } else if (mf == 4 && mwt == Wire::LengthDelimited) {
            (void)mr.readBytesVec(faceIdBytes);
        } else if (mf == 5 && mwt == Wire::Varint) {
            (void)mr.readU32(seg.packageId);
        } else if (mf == 7 && mwt == Wire::LengthDelimited) {
            (void)mr.readString(seg.key);
        } else if (mf == 10 && mwt == Wire::Varint) {
            (void)mr.readU32(seg.width);
        } else if (mf == 11 && mwt == Wire::Varint) {
            (void)mr.readU32(seg.height);
        } else {
            (void)mr.skipField(mwt);
        }
    });
    seg.fileId = bytesToHexLower(faceIdBytes);
    return seg;
}

MessageSegment parseCustomFace(std::span<const std::uint8_t> subSpan) {
    MessageSegment seg;
    seg.kind = SegmentKind::Image;
    std::vector<std::uint8_t> md5Bytes;
    std::string thumbUrl;
    std::string bigUrl;
    std::string origUrl;
    std::uint32_t size = 0;
    visitFields(subSpan, [&](ProtoReader& cr, std::uint32_t cf, ProtoWireType cwt) {
        if (cf == 2 && cwt == Wire::LengthDelimited) {
            (void)cr.readString(seg.fileName);
        } else if (cf == 13 && cwt == Wire::LengthDelimited) {
            (void)cr.readBytesVec(md5Bytes);
        } else if (cf == 14 && cwt == Wire::LengthDelimited) {
            (void)cr.readString(thumbUrl);
        } else if (cf == 15 && cwt == Wire::LengthDelimited) {
            (void)cr.readString(bigUrl);
        } else if (cf == 16 && cwt == Wire::LengthDelimited) {
            (void)cr.readString(origUrl);
        } else if (cf == 22 && cwt == Wire::Varint) {
            (void)cr.readU32(seg.width);
        } else if (cf == 23 && cwt == Wire::Varint) {
            (void)cr.readU32(seg.height);
        } else if (cf == 25 && cwt == Wire::Varint) {
            (void)cr.readU32(size);
        } else if (cf == 34 && cwt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> resvSpan;
            if (cr.readBytes(resvSpan)) {
                visitFields(resvSpan, [&](ProtoReader& rr, std::uint32_t rf, ProtoWireType rwt) {
                    if (rf == 1 && rwt == Wire::Varint) {
                        (void)rr.readU32(seg.subType);
                    } else if (rf == 9 && rwt == Wire::LengthDelimited) {
                        (void)rr.readString(seg.summary);
                    } else {
                        (void)rr.skipField(rwt);
                    }
                });
            }
        } else {
            (void)cr.skipField(cwt);
        }
    });
    seg.fileSize = size;
    seg.fileMd5 = bytesToHexLower(md5Bytes);
    seg.fileId = !seg.fileName.empty() ? seg.fileName : seg.fileMd5;
    if (!origUrl.empty()) {
        seg.url = toAbsolutePicUrl(origUrl, "gchat.qpic.cn");
    } else if (!bigUrl.empty()) {
        seg.url = toAbsolutePicUrl(bigUrl, "gchat.qpic.cn");
    } else if (!thumbUrl.empty()) {
        seg.url = toAbsolutePicUrl(thumbUrl, "gchat.qpic.cn");
    }
    if (seg.url.empty() && !md5Bytes.empty()) {
        seg.url = "https://gchat.qpic.cn/gchatpic_new/0/0-0-" + bytesToHexUpper(md5Bytes) + "/0?term=2";
    }
    if (seg.summary.empty()) {
        seg.summary = "[图片]";
    }
    return seg;
}

MessageSegment parseVideo(std::span<const std::uint8_t> subSpan) {
    MessageSegment seg;
    seg.kind = SegmentKind::Video;
    std::vector<std::uint8_t> md5Bytes;
    visitFields(subSpan, [&](ProtoReader& vr, std::uint32_t vf, ProtoWireType vwt) {
        if (vf == 1 && vwt == Wire::LengthDelimited) {
            (void)vr.readString(seg.fileId);
        } else if (vf == 2 && vwt == Wire::LengthDelimited) {
            (void)vr.readBytesVec(md5Bytes);
        } else if (vf == 3 && vwt == Wire::LengthDelimited) {
            (void)vr.readString(seg.fileName);
        } else if (vf == 5 && vwt == Wire::Varint) {
            (void)vr.readU32(seg.duration);
        } else if (vf == 6 && vwt == Wire::Varint) {
            std::uint64_t sz = 0;
            if (vr.readVarint(sz)) {
                seg.fileSize = sz;
            }
        } else if (vf == 16 && vwt == Wire::Varint) {
            (void)vr.readU32(seg.width);
        } else if (vf == 17 && vwt == Wire::Varint) {
            (void)vr.readU32(seg.height);
        } else {
            (void)vr.skipField(vwt);
        }
    });
    seg.fileMd5 = bytesToHexLower(md5Bytes);
    return seg;
}

}  // namespace deepsuki::qqnt::protocol::message_detail
