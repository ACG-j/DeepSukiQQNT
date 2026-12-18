#pragma once

#include "action_response.hpp"

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

void uploadFile(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupFiles(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupFileUrl(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void mutateGroupFiles(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
