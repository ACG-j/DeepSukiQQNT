module;
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.action_group_web;
import std;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

[[nodiscard]] std::string urlEncodeForm(std::string_view input);
[[nodiscard]] std::string extractInitialStateJson(std::string_view html);
[[nodiscard]] std::expected<nlohmann::json, std::string> parseGroupNoticeJson(
    const nlohmann::json& root);
[[nodiscard]] std::expected<nlohmann::json, std::string> parseGroupHonorHtml(
    std::uint64_t groupId,
    std::string_view type,
    std::string_view html);

void getGroupNotice(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void sendGroupNotice(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

void getGroupHonorInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

}  // namespace deepsuki::qqnt::onebot11
