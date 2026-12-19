#pragma once

#include "deepsuki/qqnt/protocol/system_services.hpp"

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "proto_fields.hpp"

namespace deepsuki::qqnt::protocol::contact_fs_oidb_reply {

// The caller owns the reply body. Business-level status fields are not interpreted here.
[[nodiscard]] inline std::expected<std::vector<std::uint8_t>, std::string> readSuccessfulBody(
    std::span<const std::uint8_t> payload,
    std::string_view label) {
    auto oidb = decodeOidb(payload);
    if (!oidb.has_value()) {
        return std::unexpected(oidb.error());
    }
    if (oidb->result != 0) {
        return std::unexpected(std::string(label) + " failed with result " + std::to_string(oidb->result) +
                               (oidb->message.empty() ? "" : ": " + oidb->message));
    }
    return std::move(oidb->body);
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
