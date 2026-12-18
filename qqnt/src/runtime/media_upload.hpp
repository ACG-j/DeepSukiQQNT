#pragma once

#include "deepsuki/qqnt/protocol/entities.hpp"
#include "deepsuki/qqnt/session/bot_session.hpp"

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace deepsuki::qqnt::runtime::detail {

void sendMediaRequest(
    const std::shared_ptr<session::BotSession>& session,
    std::string command,
    std::vector<std::uint8_t> payload,
    std::function<void(std::expected<std::vector<std::uint8_t>, std::string>)> callback);

// The caller keeps segment alive through completion.
void uploadRich(
    const std::shared_ptr<session::BotSession>& session,
    bool isGroup,
    std::uint64_t peerUin,
    const std::string& peerUid,
    protocol::MessageSegment& segment,
    std::function<void(std::expected<void, std::string>)> callback);

} // namespace deepsuki::qqnt::runtime::detail
