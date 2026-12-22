module deepsuki.qqnt.protocol.rich_media;
import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.proto_fields;

namespace deepsuki::qqnt::protocol {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using proto_fields::visitFields;

} // namespace

std::uint32_t richHighwayCommandId(RichMediaKind kind, bool isGroup, bool thumbnail) noexcept {
    switch (kind) {
        case RichMediaKind::Image: return isGroup ? 1004U : 1003U;
        case RichMediaKind::Record: return isGroup ? 1008U : 1007U;
        case RichMediaKind::Video:
            if (thumbnail) return isGroup ? 1006U : 1002U;
            return isGroup ? 1005U : 1001U;
    }
    return 0;
}

std::vector<std::uint8_t> buildNtv2HighwayExt(
    std::string_view fileUuid,
    std::string_view uKey,
    std::string_view sha1Hex,
    const std::vector<std::string>& httpUrls,
    std::span<const std::uint8_t> msgInfo) {
    ProtoWriter ext;
    ext.stringField(1, fileUuid);
    ext.stringField(2, uKey);
    if (!httpUrls.empty()) {
        ext.nestedField(
            5,
            [&](ProtoWriter& network) {
                for (const auto& url : httpUrls) {
                    std::string host = url;
                    std::uint32_t port = 80;
                    if (host.rfind("http://", 0) == 0) {
                        host.erase(0, 7);
                    }
                    const auto slash = host.find('/');
                    if (slash != std::string::npos) {
                        host.erase(slash);
                    }
                    const auto colon = host.rfind(':');
                    if (colon != std::string::npos) {
                        try {
                            port = static_cast<std::uint32_t>(std::stoul(host.substr(colon + 1)));
                        } catch (...) {
                            port = 80;
                        }
                        host.erase(colon);
                    }
                    network.nestedField(
                        1,
                        [&](ProtoWriter& ip) {
                            ip.nestedField(
                                1,
                                [&](ProtoWriter& domain) {
                                    domain.boolField(1, true);
                                    domain.stringField(2, host);
                                },
                                true);
                            ip.varintField(2, port);
                        },
                        true);
                }
            },
            true);
    }
    visitFields(msgInfo, [&](ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == 2) {
            std::span<const std::uint8_t> body;
            if (reader.readBytes(body)) {
                ext.messageField(6, body);
            }
        } else {
            (void)reader.skipField(wt);
        }
    });
    ext.varintField(10, 1024U * 1024U);
    if (!sha1Hex.empty()) {
        auto sha = parseHex(sha1Hex);
        if (sha.has_value()) {
            ext.nestedField(
                11,
                [&](ProtoWriter& hash) { hash.bytesField(1, *sha); },
                true);
        }
    }
    return ext.take();
}

std::vector<std::vector<std::uint8_t>> buildNtv2MessageElems(
    bool isGroup,
    RichMediaKind kind,
    std::span<const std::uint8_t> compatInner,
    std::span<const std::uint8_t> msgInfo) {
    std::vector<std::vector<std::uint8_t>> elems;
    // Only images carry NotOnlineImage (field 4) / CustomFace (field 8) compat elements.
    // Record compatQMsg is a RichText payload (field 4 ptt) appended at RichText level,
    // and Video compatQMsg is a VideoFile (field 19) rather than an image element.
    if (kind == RichMediaKind::Image && !compatInner.empty()) {
        ProtoWriter compat;
        compat.bytesField(isGroup ? 8 : 4, compatInner);
        elems.push_back(compat.take());
    }
    std::uint32_t business = 10;
    if (kind == RichMediaKind::Image) {
        business = isGroup ? 20U : 10U;
    } else if (kind == RichMediaKind::Record) {
        business = isGroup ? 22U : 12U;
    } else {
        business = isGroup ? 21U : 11U;
    }
    ProtoWriter elem;
    elem.nestedField(
        53,
        [&](ProtoWriter& common) {
            common.varintField(1, 48);
            common.bytesField(2, msgInfo);
            common.varintField(3, business);
        },
        true);
    elems.push_back(elem.take());
    return elems;
}

std::expected<std::vector<std::uint8_t>, std::string> extractRecordRichTextCompat(
    std::span<const std::uint8_t> compatInner) {
    if (compatInner.empty()) {
        return {};
    }
    ProtoReader reader(compatInner);
    std::uint32_t field = 0;
    std::uint32_t wt = 0;
    bool hasPtt = false;
    while (!reader.done() && reader.nextField(field, wt)) {
        if (field == 4 && wt == proto_fields::Wire::LengthDelimited) {
            std::span<const std::uint8_t> ptt;
            if (!reader.readBytes(ptt)) {
                return std::unexpected(std::string("malformed private voice compatQMsg"));
            }
            if (!ptt.empty()) {
                hasPtt = true;
            }
        } else if (!reader.skipField(wt)) {
            return std::unexpected(std::string("malformed private voice compatQMsg"));
        }
    }
    if (reader.failed()) {
        return std::unexpected(std::string("malformed private voice compatQMsg"));
    }
    if (!hasPtt) {
        return std::unexpected(std::string("private voice upload returned incomplete compatQMsg (missing RichText.ptt)"));
    }
    return std::vector<std::uint8_t>(compatInner.begin(), compatInner.end());
}

} // namespace deepsuki::qqnt::protocol
