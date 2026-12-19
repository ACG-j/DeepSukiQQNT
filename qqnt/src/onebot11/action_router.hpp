#pragma once

#include "deepsuki/qqnt/json.hpp"

#include <functional>
#include <memory>
#include <string>

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

class GroupHistoryActions;
struct OneBot11Config;

class ActionRouter {
public:
    ActionRouter(
        std::shared_ptr<runtime::BotClient> client,
        std::shared_ptr<const OneBot11Config> config);

    ActionRouter(const ActionRouter&) = delete;
    ActionRouter& operator=(const ActionRouter&) = delete;

    void invokeAction(
        const std::string& action,
        const nlohmann::json& params,
        std::function<void(nlohmann::json)> callback);

    // Invalidate pending group history requests, without gating native invocations.
    void cancelHistory();

private:
    std::shared_ptr<runtime::BotClient> client_;
    std::shared_ptr<const OneBot11Config> config_;
    std::shared_ptr<GroupHistoryActions> groupHistory_;
};

} // namespace deepsuki::qqnt::onebot11
