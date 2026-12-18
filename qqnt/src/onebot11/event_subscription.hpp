#pragma once

#include "meta_events.hpp"
#include "server_lifetime.hpp"
#include "webhook_sender.hpp"
#include "deepsuki/qqnt/onebot11/server.hpp"

#include <trantor/net/EventLoop.h>

namespace deepsuki::qqnt::onebot11 {

class ForwardServer;
class ReverseWs;

// Owns one client's listener and heartbeat timer for this endpoint only.
class EventSubscription : public std::enable_shared_from_this<EventSubscription> {
public:
    EventSubscription(std::shared_ptr<const ServerLifetime> lifetime, std::shared_ptr<runtime::BotClient> client,
                      std::shared_ptr<const OneBot11Config> config, std::shared_ptr<ForwardServer> forward,
                      std::shared_ptr<ReverseWs> reverse);
    void subscribe();
    void startHeartbeat();
    void stop();

private:
    void onMessage(const protocol::BotMessage& msg, int64_t messageId);
    void onNotice(const protocol::PushEvent& notice);
    void onRequest(const protocol::PushEvent& request);
    void broadcastEvent(const nlohmann::json& event);

    std::shared_ptr<const ServerLifetime> lifetime;
    std::shared_ptr<runtime::BotClient> client;
    std::shared_ptr<const OneBot11Config> config;
    std::shared_ptr<ForwardServer> forward;
    std::shared_ptr<ReverseWs> reverse;
    MetaEvents meta;
    WebhookSender webhooks;
    trantor::TimerId heartbeatTimer{0};
    uint64_t listenerId{0};
};

} // namespace deepsuki::qqnt::onebot11
