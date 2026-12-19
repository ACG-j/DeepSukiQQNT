module;
#include <functional>
#include <memory>
#include <string>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.action_router;
import deepsuki.qqnt.onebot11.action_history;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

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
