module;
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.outbound_types;
import deepsuki.qqnt.protocol.message_types;

export namespace deepsuki::qqnt::runtime {

struct CachedOutboundMessage {
    std::uint64_t senderUin{0};
    std::string senderUid;
    std::string senderName;
    std::uint64_t time{0};
    std::vector<protocol::MessageSegment> segments;
};

struct PreparedOutbound {
    std::vector<protocol::MessageSegment> segments;
    std::optional<protocol::SendMessageResult> alreadySent;
};

} // namespace deepsuki::qqnt::runtime
