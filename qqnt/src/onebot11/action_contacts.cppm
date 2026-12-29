module;

export module deepsuki.qqnt.onebot11.action_contacts;

import nlohmann.json;

import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

void getFriendList(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getFriendsWithCategory(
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

void getUnidirectionalFriendList(
    runtime::BotClient& client,
    ActionCompletion finish);

void getRecentContact(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setPinFriend(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getFriendRequests(
    runtime::BotClient& client,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
