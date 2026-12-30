module;
#include <string_view>

export module deepsuki.qqnt.onebot11.action_file_download;

import std;
import nlohmann.json;

import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

[[nodiscard]] std::string extractContentDispositionFilename(std::string_view header);
[[nodiscard]] std::string deriveDownloadFilename(std::string_view url, std::string_view contentDisposition = {});

void downloadFile(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
