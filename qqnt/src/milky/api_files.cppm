module;
#include <functional>
#include <memory>
#include <string>

export module deepsuki.qqnt.milky.api_files;

import nlohmann.json;

import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::milky::detail {

// Handles all Milky v1.3 file API endpoints. Returns true if `name` was handled.
bool dispatchFileApi(
    const std::shared_ptr<runtime::BotClient>& client,
    const std::string& name,
    const nlohmann::json& req,
    std::function<void(nlohmann::json)> reply);

} // namespace deepsuki::qqnt::milky::detail
