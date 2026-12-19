module;
#include <memory>
#include <mutex>
#include <string_view>
#include <vector>
#include <trantor/net/InetAddress.h>

export module deepsuki.qqnt.onebot11.reverse_ws;
import deepsuki.qqnt.onebot11.action_router;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.meta_events;
import deepsuki.qqnt.onebot11.server_lifetime;

export namespace deepsuki::qqnt::onebot11 {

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
