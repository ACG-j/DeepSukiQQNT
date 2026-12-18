#pragma once

#include "action_response.hpp"

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

void getStatus(
    runtime::BotClient& client,
    ActionCompletion finish);

void getVersionInfo(
    ActionCompletion finish);

void getLoginInfo(
    runtime::BotClient& client,
    ActionCompletion finish);

void getAccountCredentials(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void setOnlineStatus(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
