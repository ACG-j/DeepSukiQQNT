module deepsuki.qqnt.runtime.forward_sources;
import std;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.outbound_types;

namespace deepsuki::qqnt::runtime::detail {

std::vector<std::size_t> resolveForwardSources(
    std::span<protocol::ForwardNode> nodes,
    std::uint64_t selfUin,
    std::string_view selfUid,
    const std::function<std::optional<CachedOutboundMessage>(std::int64_t)>& lookup) {
    std::vector<std::size_t> inlineNodes;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        auto& node = nodes[i];
        if (node.uid.empty() && node.uin == selfUin) node.uid = selfUid;
        auto cached = node.sourceMessageId && lookup ? lookup(*node.sourceMessageId) : std::nullopt;
        if (cached) {
            node.uin = cached->senderUin;
            node.uid = std::move(cached->senderUid);
            if (node.name.empty()) node.name = std::move(cached->senderName);
            node.time = cached->time;
        }
        if (node.name.empty()) node.name = std::to_string(node.uin);
        if (cached && !cached->segments.empty()) {
            node.content = std::move(cached->segments);
        } else if (!node.content.empty()) {
            inlineNodes.push_back(i);
        }
    }
    return inlineNodes;
}

} // namespace deepsuki::qqnt::runtime::detail
