module deepsuki.qqnt.protocol.message_codec:element_payloads;
import std;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::protocol::message_detail {

MessageSegment parseOfflineImage(std::span<const std::uint8_t> data);
MessageSegment parseMarketFace(std::span<const std::uint8_t> data);
MessageSegment parseCustomFace(std::span<const std::uint8_t> data);
MessageSegment parseVideo(std::span<const std::uint8_t> data);
std::optional<MessageSegment> parseCommonElem(
    std::span<const std::uint8_t> data, std::uint32_t& outCommonServiceType, std::uint32_t& outCommonBusiType);

}  // namespace deepsuki::qqnt::protocol::message_detail
