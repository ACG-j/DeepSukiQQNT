module;
#include <memory>
#include <string>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.action_interactions;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

void sendPoke(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void setGroupReaction(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void sendLike(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void recallPoke(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void setInputStatus(
    const std::shared_ptr<runtime::BotClient>& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
