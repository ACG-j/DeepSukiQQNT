module;
#include <cstdint>
#include <memory>
#include <trantor/net/EventLoop.h>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.event_subscription;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.forward_server;
import deepsuki.qqnt.onebot11.meta_events;
import deepsuki.qqnt.onebot11.reverse_ws;
import deepsuki.qqnt.onebot11.server_lifetime;
import deepsuki.qqnt.onebot11.webhook_sender;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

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
