#pragma once

#include "action_response.hpp"

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

void setGroupAddRequest(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupWholeBan(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupBan(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupKick(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupName(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupCard(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupSpecialTitle(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupLeave(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupRemark(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void sendGroupSign(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupAtAllRemain(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupAdmin(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
