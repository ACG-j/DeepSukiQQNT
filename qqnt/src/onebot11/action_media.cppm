module;

export module deepsuki.qqnt.onebot11.action_media;

import nlohmann.json;

import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

void canSendMedia(
    ActionCompletion finish);

void getImage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getRecord(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getVideo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getRKeys(
    runtime::BotClient& client,
    ActionCompletion finish);

void ocrImage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
