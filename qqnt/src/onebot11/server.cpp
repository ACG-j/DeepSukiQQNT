// GCC -O0: include <atomic> before module imports to avoid duplicate memory_order operators.
#include "server_lifetime.hpp"
#include "deepsuki/qqnt/onebot11/server.hpp"

#include "action_router.hpp"
#include "event_subscription.hpp"
#include "forward_server.hpp"
#include "reverse_ws.hpp"

#include <utility>

namespace deepsuki::qqnt::onebot11 {

struct OneBot11Server::Impl {
    Impl(trantor::EventLoop* eventLoop, std::shared_ptr<runtime::BotClient> client, OneBot11Config cfg)
        : lifetime(std::make_shared<ServerLifetime>(eventLoop)) {
        auto config = std::make_shared<const OneBot11Config>(std::move(cfg));
        const MetaEvents meta(client);
        actions = std::make_shared<ActionRouter>(client, config);
        forward = std::make_shared<ForwardServer>(eventLoop, config, actions, meta);
        reverse = std::make_shared<ReverseWs>(lifetime, config, actions, meta);
        events = std::make_shared<EventSubscription>(lifetime, std::move(client), config, forward, reverse);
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
