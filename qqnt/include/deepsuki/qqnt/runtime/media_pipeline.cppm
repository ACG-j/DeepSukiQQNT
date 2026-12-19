module;
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.media_pipeline;
import deepsuki.qqnt.protocol.message_types;
export import deepsuki.qqnt.runtime.outbound_types;
import deepsuki.qqnt.session.bot_session;

export namespace deepsuki::qqnt::runtime {

void prepareOutboundSegments(
    const std::shared_ptr<session::BotSession>& session,
    protocol::ChatType chatType,
    std::uint64_t peerUin,
    std::string peerUid,
    std::vector<protocol::MessageSegment> segments,
    std::function<std::optional<CachedOutboundMessage>(std::int64_t)> lookup,
    std::function<void(std::expected<PreparedOutbound, std::string>)> callback);

} // namespace deepsuki::qqnt::runtime
