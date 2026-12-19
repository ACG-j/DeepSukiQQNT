module deepsuki.qqnt.protocol.highway_session;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
namespace Wire = proto_fields::Wire;
using proto_fields::visitFields;

std::string formatIpv4HostOrderOrBe(std::uint32_t raw) {
    // SubCmd0x501 IpAddr encodes fixed32 little-endian uint32 where byte 0 is MSB/LSB per QQ convention:
    // The address is stored least-significant byte first.
    return std::to_string(raw & 0xFFU) + "." +
           std::to_string((raw >> 8) & 0xFFU) + "." +
           std::to_string((raw >> 16) & 0xFFU) + "." +
           std::to_string((raw >> 24) & 0xFFU);
}

void writePackedU32(ProtoWriter& writer, std::uint32_t field, std::span<const std::uint32_t> vals) {
    if (vals.empty()) {
        return;
    }
    std::vector<std::uint8_t> packed;
    for (std::uint32_t v : vals) {
        while (v >= 0x80U) {
            packed.push_back(static_cast<std::uint8_t>((v & 0x7FU) | 0x80U));
            v >>= 7;
        }
        packed.push_back(static_cast<std::uint8_t>(v));
    }
    writer.bytesField(field, packed);
}

}  // namespace

std::vector<std::uint8_t> buildHighwaySessionReq(std::span<const std::uint8_t> a2Ticket) {
    static constexpr std::array<std::uint32_t, 4> kServiceTypes = {1, 5, 10, 21};
    ProtoWriter req;
    req.nestedField(
        1281,
        [&](ProtoWriter& sub) {
            sub.varintField(1, 0);
            sub.varintField(2, 0);
            sub.varintField(3, 16);
            sub.varintField(4, 0);
            sub.bytesField(5, a2Ticket);
            sub.varintField(6, 3);
            writePackedU32(sub, 7, kServiceTypes);
            sub.varintField(9, 2);
            sub.varintField(10, 9);
            sub.varintField(11, 8);
            sub.stringField(15, "1.0.1");
        },
        true);
    return req.take();
}

std::expected<HighwaySessionResult, std::string> parseHighwaySessionResp(
    std::span<const std::uint8_t> payload,
    std::uint64_t botUin) {
    if (payload.empty()) {
        return std::unexpected("Empty HttpConn.0x6ff_501 response");
    }
    HighwaySessionResult out;
    std::span<const std::uint8_t> subSpan;
    visitFields(payload, [&](ProtoReader& r, std::uint32_t f, std::uint32_t wt) {
        if (f == 1281 && wt == Wire::LengthDelimited) {
            (void)r.readBytes(subSpan);
        } else {
            (void)r.skipField(wt);
        }
    });
    if (subSpan.empty()) {
        return std::unexpected("Missing field 1281 in HttpConn.0x6ff_501 response");
    }

    const std::string uinStr = std::to_string(botUin);
    visitFields(subSpan, [&](ProtoReader& sr, std::uint32_t sf, std::uint32_t swt) {
        if (sf == 1 && swt == Wire::LengthDelimited) {
            (void)sr.readBytesVec(out.sigSession);
        } else if (sf == 2 && swt == Wire::LengthDelimited) {
            (void)sr.readBytesVec(out.sessionKey);
        } else if (sf == 3 && swt == Wire::LengthDelimited) {
            std::span<const std::uint8_t> srvSpan;
            if (!sr.readBytes(srvSpan)) {
                return;
            }
            std::uint32_t serviceType = 0;
            std::vector<std::string> urls;
            visitFields(srvSpan, [&](ProtoReader& vr, std::uint32_t vf, std::uint32_t vwt) {
                if (vf == 1 && vwt == Wire::Varint) {
                    (void)vr.readU32(serviceType);
                } else if (vf == 2 && vwt == Wire::LengthDelimited) {
                    std::span<const std::uint8_t> addrSpan;
                    if (!vr.readBytes(addrSpan)) {
                        return;
                    }
                    std::uint32_t ip = 0;
                    std::uint32_t port = 0;
                    visitFields(addrSpan, [&](ProtoReader& ar, std::uint32_t af, std::uint32_t awt) {
                        if (af == 2 && awt == Wire::Fixed32) {
                            (void)ar.readFixed32(ip);
                        } else if (af == 3 && awt == Wire::Varint) {
                            (void)ar.readU32(port);
                        } else {
                            (void)ar.skipField(awt);
                        }
                    });
                    if (ip != 0 && port != 0) {
                        urls.push_back(
                            formatIpv4HostOrderOrBe(ip) + ":" + std::to_string(port) +
                            "/cgi-bin/httpconn?htcmd=0x6FF0087&uin=" + uinStr);
                    }
                } else {
                    (void)vr.skipField(vwt);
                }
            });
            out.serversByServiceType[serviceType] = std::move(urls);
        } else {
            (void)sr.skipField(swt);
        }
    });
    return out;
}

}  // namespace deepsuki::qqnt::protocol
