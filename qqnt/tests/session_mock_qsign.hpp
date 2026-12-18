#pragma once

#include <trantor/net/TcpServer.h>

#include <atomic>
#include <cstdint>

namespace session_lifecycle_test {

class MockChannel;

// Owns the loopback HTTP listener. The fixture starts and stops it on the loop.
class MockQSign {
public:
    MockQSign(trantor::EventLoop* loop, MockChannel& channel);
    void start(std::uint64_t uin);
    void stop() { server_.stop(); }
    std::uint16_t port() const noexcept { return port_; }
    void setHangSign(bool hang) { hangSign_.store(hang, std::memory_order_relaxed); }
    void requireSignKey(bool required) { requireSignKey_.store(required, std::memory_order_relaxed); }
    bool sawQrSignInput() const noexcept { return validQrSign_.load(std::memory_order_relaxed); }

private:
    MockChannel& channel_;
    trantor::TcpServer server_;
    std::uint16_t port_{0};
    std::atomic<bool> hangSign_{false};
    std::atomic<bool> requireSignKey_{false};
    std::atomic<bool> validQrSign_{false};
};

} // namespace session_lifecycle_test
