#pragma once

#include "action_response.hpp"

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

void getFriendList(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupList(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupMemberList(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupMemberInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getStrangerInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void deleteFriend(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setFriendAddRequest(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
