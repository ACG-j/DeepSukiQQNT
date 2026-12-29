module;
#include <string>

export module deepsuki.qqnt.onebot11.action_account;

import nlohmann.json;

import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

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

void setSelfLongNick(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getOnlineClients(
    ActionCompletion finish);

void setQqProfile(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setQqAvatar(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getClientKey(
    runtime::BotClient& client,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
