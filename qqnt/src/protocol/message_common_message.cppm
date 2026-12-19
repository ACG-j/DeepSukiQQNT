module deepsuki.qqnt.protocol.message_codec:common_message;
import std;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::protocol::message_detail {

// Callers decide whether an empty embedded CommonMessage is allowed.
BotMessage parseCommonMessageInternal(std::span<const std::uint8_t> data, std::uint64_t selfUin);

}  // namespace deepsuki::qqnt::protocol::message_detail
