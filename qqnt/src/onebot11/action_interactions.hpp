#pragma once

#include "action_response.hpp"

#include <memory>

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

void sendPoke(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupReaction(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void sendLike(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void recallPoke(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setInputStatus(
    const std::shared_ptr<runtime::BotClient>& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
