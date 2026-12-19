module;
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.forward_nodes;
import std;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::onebot11 {
namespace {

std::optional<std::uint64_t> forwardNodeUin(const nlohmann::json& item, const char* key) {
    const auto it = item.find(key);
    if (it == item.end() || it->is_null()) return std::nullopt;
    if (it->is_number_unsigned()) return it->get<std::uint64_t>();
    if (it->is_number_integer()) {
        const auto value = it->get<std::int64_t>();
        if (value >= 0) return static_cast<std::uint64_t>(value);
        return std::nullopt;
    }
    if (it->is_string()) {
        const auto& text = it->get_ref<const std::string&>();
        std::uint64_t value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (!text.empty() && error == std::errc{} && end == text.data() + text.size()) return value;
    }
    return std::nullopt;
}

std::expected<protocol::ForwardNode, std::string> parseNode(const nlohmann::json& item) {
    if (!item.is_object()) return std::unexpected("forward node must be an object");
    const auto userId = forwardNodeUin(item, "user_id");
    const auto uin = forwardNodeUin(item, "uin");
    if ((item.contains("user_id") && !item["user_id"].is_null() && !userId) ||
        (item.contains("uin") && !item["uin"].is_null() && !uin)) {
        return std::unexpected("invalid forward node user id");
    }
    protocol::ForwardNode node;
    node.uin = userId.value_or(uin.value_or(0));
    if (item.contains("nickname") && item["nickname"].is_string()) node.name = item["nickname"].get<std::string>();
    else if (item.contains("name") && item["name"].is_string()) node.name = item["name"].get<std::string>();
    if (item.contains("uid") && item["uid"].is_string()) node.uid = item["uid"].get<std::string>();
    node.time = forwardNodeUin(item, "time").value_or(0);
    if (item.contains("id")) {
        const auto id = forwardNodeUin(item, "id");
        if (!id || *id > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return std::unexpected("invalid forward message id");
        }
        node.sourceMessageId = static_cast<std::int64_t>(*id);
    }
    if (item.contains("content")) {
        auto content = parseMessageJson(item.at("content"));
        if (!content) return std::unexpected(content.error());
        node.content = std::move(*content);
    }
    return node;
}

} // namespace

std::expected<void, std::string> decodeForwardNodes(std::span<protocol::MessageSegment> segments) {
    // CQ parsing normalizes each inline node into a one-entry array. Expand it
    // here, not in the runtime, so send errors keep their OneBot return code.
    std::vector<protocol::MessageSegment*> pending;
    for (auto& seg : segments) {
        if (seg.kind == protocol::SegmentKind::Forward && !seg.appPayload.empty()) pending.push_back(&seg);
    }
    while (!pending.empty()) {
        auto& seg = *pending.back();
        pending.pop_back();
        auto payload = nlohmann::json::parse(seg.appPayload, nullptr, false);
        if (!payload.is_array()) return std::unexpected("forward payload is not a node array");
        seg.appPayload.clear();
        for (const auto& item : payload) {
            auto node = parseNode(item);
            if (!node) return std::unexpected(node.error());
            seg.forwardNodes.push_back(std::move(*node));
        }
        for (auto& node : seg.forwardNodes) {
            for (auto& part : node.content) {
                if (part.kind == protocol::SegmentKind::Forward && !part.appPayload.empty()) pending.push_back(&part);
            }
        }
    }
    return {};
}

std::expected<protocol::MessageSegment, std::string> parseForwardMessage(const nlohmann::json& messages) {
    if (!messages.is_array()) return std::unexpected("forward payload is not a node array");
    if (messages.empty()) return std::unexpected("forward message has no nodes");
    protocol::MessageSegment seg;
    seg.kind = protocol::SegmentKind::Forward;
    seg.forwardNodes.reserve(messages.size());
    for (const auto& item : messages) {
        const auto data = item.find("data");
        auto node = parseNode(data != item.end() && data->is_object() ? *data : item);
        if (!node) return std::unexpected(node.error());
        if (auto result = decodeForwardNodes(node->content); !result) return std::unexpected(result.error());
        seg.forwardNodes.push_back(std::move(*node));
    }
    return seg;
}

} // namespace deepsuki::qqnt::onebot11
