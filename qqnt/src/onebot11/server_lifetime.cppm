module;
#include <atomic>
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

export module deepsuki.qqnt.onebot11.server_lifetime;

export namespace deepsuki::qqnt::onebot11 {

// Only the server changes the run state. Pending callbacks can observe stop
// without keeping the server or its listeners alive. The loop is caller-owned.
struct ServerLifetime {
    trantor::EventLoop* loop;
    std::atomic_bool running{false};
};

} // namespace deepsuki::qqnt::onebot11
