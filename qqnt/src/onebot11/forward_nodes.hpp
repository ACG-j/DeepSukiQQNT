#pragma once

#include <nlohmann/json.hpp>

#include <expected>
#include <span>
#include <string>

import deepsuki.qqnt.protocol.message_types;

namespace deepsuki::qqnt::onebot11 {

// send_*_forward_msg accepts both bare nodes and {type: "node", data: ...}.
std::expected<protocol::MessageSegment, std::string> parseForwardMessage(const nlohmann::json& messages);

// Resolve inline CQ nodes before send_msg hands its segments to the runtime.
std::expected<void, std::string> decodeForwardNodes(std::span<protocol::MessageSegment> segments);

} // namespace deepsuki::qqnt::onebot11
