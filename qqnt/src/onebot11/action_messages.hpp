#pragma once

#include "action_response.hpp"

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

void getMessage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    const std::string& postFormat,
    ActionCompletion finish);

void sendMessage(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void deleteMessage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setEssenceMessage(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void sendForwardMessage(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void getForwardMessage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    const std::string& postFormat,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
