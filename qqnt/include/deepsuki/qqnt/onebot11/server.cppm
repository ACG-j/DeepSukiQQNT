module;
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

// Independent OneBot 11 HTTP API, Forward/Reverse WebSocket, and Webhook server
// built directly on Trantor without Drogon process-wide singleton dependencies.
// The caller's EventLoop must remain running until OneBot11Server is stopped and destroyed.
class OneBot11Server {
public:
    OneBot11Server(
        trantor::EventLoop* loop,
        std::shared_ptr<runtime::BotClient> client,
        OneBot11Config config = {});
    ~OneBot11Server();

    OneBot11Server(const OneBot11Server&) = delete;
    OneBot11Server& operator=(const OneBot11Server&) = delete;

    void start();
    void stop();

    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] uint16_t httpPort() const noexcept;
    [[nodiscard]] uint16_t wsPort() const noexcept;
    [[nodiscard]] size_t forwardWsClientCount() const noexcept;

    // Directly invokes an OneBot 11 action JSON payload (e.g. for embedded callers or tests).
    void invokeAction(
        const std::string& action,
        const nlohmann::json& params,
        std::function<void(nlohmann::json response)> callback);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}  // namespace deepsuki::qqnt::onebot11
