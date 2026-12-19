module deepsuki.qqnt.protocol.message_codec:element_decode;
import std;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::protocol::message_detail {

std::optional<MessageSegment> parseSingleElem(
    std::span<const std::uint8_t> elemBytes, std::uint32_t& outCommonServiceType, std::uint32_t& outCommonBusiType);

}  // namespace deepsuki::qqnt::protocol::message_detail
