module;
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module deepsuki.qqnt.milky.protocol_adapter;

import nlohmann.json;

import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;

export namespace deepsuki::qqnt::milky::detail {

uint64_t jU64(const nlohmann::json& j, const char* key, uint64_t def = 0);
std::string jStr(const nlohmann::json& j, const char* key, std::string_view def = {});
bool jBool(const nlohmann::json& j, const char* key, bool def = false);
nlohmann::json milkyOk(nlohmann::json data);
nlohmann::json milkyErr(int64_t retcode, std::string message);

std::expected<std::vector<protocol::MessageSegment>, std::string> parseMilkyOutgoingSegments(
    const nlohmann::json& arr);
nlohmann::json toMilkySegments(const std::vector<protocol::MessageSegment>& segs);
nlohmann::json toMilkyIncomingMessage(const protocol::BotMessage& msg);

// Event name and payload, materialized only by the adapter and the server.
using MilkyEvent = std::pair<std::string_view, nlohmann::json>;

std::optional<MilkyEvent> toMilkyNotice(const protocol::PushEvent& notice);
std::optional<MilkyEvent> toMilkyRequest(const protocol::PushEvent& req);
std::string encodeMilkyEvent(int64_t time, uint64_t selfId, std::string_view eventType,
                             nlohmann::json data);

} // namespace deepsuki::qqnt::milky::detail
