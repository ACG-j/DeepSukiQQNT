#pragma once

#include "deepsuki/qqnt/protocol/entities.hpp"

#include <cstdint>

namespace deepsuki::qqnt::protocol::contact_profile_wire {

[[nodiscard]] inline BotGender decodeGender(uint64_t raw) noexcept {
    if (raw == 1) {
        return BotGender::Male;
    }
    if (raw == 2) {
        return BotGender::Female;
    }
    return BotGender::Unknown;
}

}  // namespace deepsuki::qqnt::protocol::contact_profile_wire
