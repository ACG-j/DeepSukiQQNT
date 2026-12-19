module;
#include <string>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.action_qzone;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

void listQzoneContent(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

void mutateQzoneContent(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
