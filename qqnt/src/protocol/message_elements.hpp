#pragma once

#include "deepsuki/qqnt/protocol/message_codec.hpp"

namespace deepsuki::qqnt::protocol::message_detail {

std::optional<MessageSegment> parseSingleElem(
    std::span<const uint8_t> elemBytes, uint32_t& outCommonServiceType, uint32_t& outCommonBusiType);

MessageSegment parseOfflineImage(std::span<const uint8_t> data);
MessageSegment parseMarketFace(std::span<const uint8_t> data);
MessageSegment parseCustomFace(std::span<const uint8_t> data);
MessageSegment parseVideo(std::span<const uint8_t> data);
std::optional<MessageSegment> parseCommonElem(
    std::span<const uint8_t> data, uint32_t& outCommonServiceType, uint32_t& outCommonBusiType);

}  // namespace deepsuki::qqnt::protocol::message_detail
