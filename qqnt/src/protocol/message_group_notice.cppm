module deepsuki.qqnt.protocol.message_codec:group_notice;
import std;
import deepsuki.qqnt.protocol.push_events;

namespace deepsuki::qqnt::protocol::message_detail {

std::expected<PushEvent, std::string> parse0x2DCNotice(
    std::uint32_t contentSubType,
    std::uint64_t selfUin,
    std::span<const std::uint8_t> msgContent);

}  // namespace deepsuki::qqnt::protocol::message_detail
