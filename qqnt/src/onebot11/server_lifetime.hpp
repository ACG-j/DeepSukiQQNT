#pragma once

#include <atomic>

namespace trantor {
class EventLoop;
}

namespace deepsuki::qqnt::onebot11 {

// Only the server changes the run state. Pending callbacks can observe stop
// without keeping the server or its listeners alive. The loop is caller-owned.
struct ServerLifetime {
    trantor::EventLoop* loop;
    std::atomic_bool running{false};
};

} // namespace deepsuki::qqnt::onebot11
