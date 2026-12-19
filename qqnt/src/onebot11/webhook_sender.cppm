module;
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

export module deepsuki.qqnt.onebot11.webhook_sender;
import deepsuki.qqnt.onebot11.config;

export namespace deepsuki::qqnt::onebot11 {

class WebhookSender {
public:
    void post(trantor::EventLoop* loop, const OneBot11Config& config, uint64_t selfId,
              const std::string& body);

private:
    // Pending requests can complete after the endpoint has been stopped.
    std::shared_ptr<std::atomic_size_t> active = std::make_shared<std::atomic_size_t>(0);
};

} // namespace deepsuki::qqnt::onebot11
