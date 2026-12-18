#pragma once

#include "meta_events.hpp"
#include "server_lifetime.hpp"

#include <trantor/net/InetAddress.h>

#include <mutex>
#include <vector>

namespace deepsuki::qqnt::onebot11 {

class ActionRouter;
struct OneBot11Config;

// One link per configured endpoint; retries keep the old link, never a new run's link.
class ReverseWs : public std::enable_shared_from_this<ReverseWs> {
public:
    ReverseWs(std::shared_ptr<const ServerLifetime> lifetime, std::shared_ptr<const OneBot11Config> config,
              std::shared_ptr<ActionRouter> actions, MetaEvents meta);
    void start();
    void stop();
    void broadcast(std::string_view text);

private:
    struct Link;
    void scheduleRetry(const std::shared_ptr<Link>& link);
    void resolve(const std::shared_ptr<Link>& link);
    void connect(const std::shared_ptr<Link>& link, const trantor::InetAddress& address);

    std::shared_ptr<const ServerLifetime> lifetime;
    std::shared_ptr<const OneBot11Config> config;
    std::shared_ptr<ActionRouter> actions;
    MetaEvents meta;
    std::mutex wsMutex;
    std::vector<std::shared_ptr<Link>> reverseLinks;
};

} // namespace deepsuki::qqnt::onebot11
