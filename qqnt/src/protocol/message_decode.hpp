#pragma once

#include "deepsuki/qqnt/protocol/message_codec.hpp"

namespace deepsuki::qqnt::protocol::message_detail {

BotMessage parseCommonMessageInternal(std::span<const uint8_t> data, uint64_t selfUin);

std::expected<PushEvent, std::string> parse0x2DCNotice(
    uint32_t contentSubType,
    uint64_t selfUin,
    std::span<const uint8_t> msgContent);

}  // namespace deepsuki::qqnt::protocol::message_detail
