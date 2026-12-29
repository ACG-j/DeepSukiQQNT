module;
#include <string>

export module deepsuki.qqnt.onebot11.action_files;

import nlohmann.json;

import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

void uploadFile(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupFiles(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupFileSystemInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupFileUrl(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getPrivateFileUrl(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getFile(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void downloadFile(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void mutateGroupFiles(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
