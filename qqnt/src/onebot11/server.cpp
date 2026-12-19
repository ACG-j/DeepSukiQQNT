module;
// GCC -O0: include <atomic> before module imports to avoid duplicate memory_order operators.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.server;
import std;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.onebot11.action_router;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.event_subscription;
import deepsuki.qqnt.onebot11.forward_server;
import deepsuki.qqnt.onebot11.meta_events;
import deepsuki.qqnt.onebot11.reverse_ws;
import deepsuki.qqnt.onebot11.server_lifetime;
import deepsuki.qqnt.runtime.bot_client;

namespace deepsuki::qqnt::onebot11 {

struct OneBot11Server::Impl {
    Impl(trantor::EventLoop* eventLoop, std::shared_ptr<runtime::BotClient> client, OneBot11Config cfg)
        : lifetime(std::make_shared<ServerLifetime>(eventLoop)) {
        auto config = std::make_shared<const OneBot11Config>(std::move(cfg));
        const MetaEvents meta(client);
        actions = std::make_shared<ActionRouter>(client, config);
        auto actionRouter = actions;
        const ActionInvoker actionInvoker =
            [actionRouter](std::string_view action, const nlohmann::json& params,
                      std::function<void(nlohmann::json)> callback) {
                actionRouter->invokeAction(std::string(action), params, std::move(callback));
            };
        forward = std::make_shared<ForwardServer>(eventLoop, config, actionInvoker, meta);
        reverse = std::make_shared<ReverseWs>(lifetime, config, actionInvoker, meta);
        const auto eventPublisher = [forward = forward, reverse = reverse](std::string_view text) {
            forward->broadcast(text);
            reverse->broadcast(text);
        };
        events = std::make_shared<EventSubscription>(
            lifetime, std::move(client), config, eventPublisher);
    }

    std::shared_ptr<ServerLifetime> lifetime;
    std::shared_ptr<ActionRouter> actions;
    std::shared_ptr<ForwardServer> forward;
    std::shared_ptr<ReverseWs> reverse;
    std::shared_ptr<EventSubscription> events;
};

OneBot11Server::OneBot11Server(
    trantor::EventLoop* loop,
    std::shared_ptr<runtime::BotClient> client,
    OneBot11Config config)
    : impl_(std::make_shared<Impl>(loop, std::move(client), std::move(config))) {}

OneBot11Server::~OneBot11Server() {
    stop();
}

void OneBot11Server::start() {
    if (!impl_->lifetime->loop || impl_->lifetime->running.exchange(true)) return;
    impl_->events->subscribe();
    impl_->forward->start();
    impl_->events->startHeartbeat();
    impl_->reverse->start();
}

void OneBot11Server::stop() {
    if (!impl_->lifetime->running.exchange(false)) return;
    impl_->actions->cancelHistory();
    impl_->events->stop();
    impl_->forward->closeWebSockets();
    impl_->reverse->stop();
    impl_->forward->stopListeners();
}

bool OneBot11Server::isRunning() const noexcept {
    return impl_->lifetime->running.load();
}

uint16_t OneBot11Server::httpPort() const noexcept {
    return impl_->forward->httpPort();
}

uint16_t OneBot11Server::wsPort() const noexcept {
    return impl_->forward->wsPort();
}

size_t OneBot11Server::forwardWsClientCount() const noexcept {
    return impl_->forward->wsCount();
}

void OneBot11Server::invokeAction(
    const std::string& action,
    const nlohmann::json& params,
    std::function<void(nlohmann::json response)> callback) {
    impl_->actions->invokeAction(action, params, std::move(callback));
}

} // namespace deepsuki::qqnt::onebot11
