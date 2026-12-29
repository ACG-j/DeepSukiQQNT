module;

export module deepsuki.qqnt.onebot11.action_group;

import nlohmann.json;

import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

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

void setGroupOwner(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupShutList(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupSystemMsg(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupPortrait(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setPinGroup(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
