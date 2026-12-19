module;
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.runtime.forward_sources;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.outbound_types;

export namespace deepsuki::qqnt::runtime::detail {

// A cached message supplies its sender and original elements. Only inline
// content (including a cache miss fallback) needs fresh image uploads.
std::vector<std::size_t> resolveForwardSources(
    std::span<protocol::ForwardNode> nodes,
    std::uint64_t selfUin,
    std::string_view selfUid,
    const std::function<std::optional<CachedOutboundMessage>(std::int64_t)>& lookup);

} // namespace deepsuki::qqnt::runtime::detail
