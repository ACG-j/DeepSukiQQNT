module;
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module deepsuki.qqnt.protocol.contact_fs_oidb_reply;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.proto_fields;
import deepsuki.qqnt.protocol.oidb;

export namespace deepsuki::qqnt::protocol::contact_fs_oidb_reply {

// The caller owns the reply body. Business-level status fields are not interpreted here.
[[nodiscard]] inline std::expected<std::vector<std::uint8_t>, std::string> readSuccessfulBody(
    std::span<const std::uint8_t> payload,
    std::string_view label) {
    return checkSimpleOidb(payload, label).transform([](OidbEnvelope&& reply) {
        return std::move(reply.body);
    });
}

// The view borrows body. Like the original decoders, use the last matching field
// and leave the view empty when there was no match.
[[nodiscard]] inline std::span<const std::uint8_t> readLastLengthDelimitedField(
    std::span<const std::uint8_t> body,
    std::uint32_t responseField) {
    std::span<const std::uint8_t> response;
    proto_fields::visitFields(body, [&](codec::ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == responseField && wt == proto_fields::Wire::LengthDelimited) {
            (void)reader.readBytes(response);
        } else {
            (void)reader.skipField(wt);
        }
    });
    return response;
}

}  // namespace deepsuki::qqnt::protocol::contact_fs_oidb_reply
