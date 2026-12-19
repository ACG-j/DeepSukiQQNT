#pragma once

#include "contact_fs_oidb_reply.hpp"

namespace deepsuki::qqnt::protocol::group_fs_wire {

inline constexpr std::uint32_t kApplicationId = 7;
inline constexpr std::uint32_t kFileBusId = 102;

struct FileAck {
    std::int64_t code{0};
    std::string message;
};

[[nodiscard]] inline FileAck readFileAck(std::span<const std::uint8_t> body) {
    FileAck ack;
    proto_fields::visitFields(body, [&](codec::ProtoReader& reader, std::uint32_t field, std::uint32_t wt) {
        if (field == 1 && wt == 0) {
            std::int32_t code = 0;
            if (reader.readI32(code)) {
                ack.code = code;
            }
        } else if (field == 2 && wt == 2) {
            (void)reader.readString(ack.message);
        } else {
            (void)reader.skipField(wt);
        }
    });
    return ack;
}

}  // namespace deepsuki::qqnt::protocol::group_fs_wire
