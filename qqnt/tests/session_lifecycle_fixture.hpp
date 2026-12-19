#pragma once

#include <atomic>
#include <cstdint>

#include "session_mock_channel.hpp"
#include "session_mock_login.hpp"
#include "session_mock_msf.hpp"
#include "session_mock_qsign.hpp"

namespace session_lifecycle_test {

// Owns both listeners and the scenario they share. The test owns the event
// loop and keeps it alive through stop() and destruction of this fixture.
class LoopbackMockServer {
public:
    explicit LoopbackMockServer(trantor::EventLoop* loop)
        : loop_(loop), channel_(loop), msf_(loop, channel_, login_), sign_(loop, channel_) {}
    ~LoopbackMockServer();

    void start();
    void stop();
    void usePlaceholderUin() { mockUin_ = 0; } // Before start().

    MockMsf& msf() noexcept { return msf_; }
    MockQSign& sign() noexcept { return sign_; }
    MockChannel& channel() noexcept { return channel_; }
    MockLogin& login() noexcept { return login_; }

private:
    void shutdown();
    trantor::EventLoop* loop_;
    // Scenario and login state outlive the listeners that borrow them.
    MockChannel channel_;
    MockLogin login_;
    MockMsf msf_;
    MockQSign sign_;
    std::uint64_t mockUin_{10001};
    std::atomic<bool> stopped_{false};
};

} // namespace session_lifecycle_test
