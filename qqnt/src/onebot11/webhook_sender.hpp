#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace trantor {
class EventLoop;
}

namespace deepsuki::qqnt::onebot11 {

struct OneBot11Config;

class WebhookSender {
public:
    void post(trantor::EventLoop* loop, const OneBot11Config& config, uint64_t selfId,
              const std::string& body);

private:
    // Pending requests can complete after the endpoint has been stopped.
    std::shared_ptr<std::atomic_size_t> active = std::make_shared<std::atomic_size_t>(0);
};

} // namespace deepsuki::qqnt::onebot11
