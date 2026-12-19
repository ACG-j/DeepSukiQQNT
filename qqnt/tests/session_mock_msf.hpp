#pragma once

#include <trantor/net/TcpConnection.h>
#include <trantor/net/TcpServer.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <mutex>
#include <span>
#include <string>

namespace session_lifecycle_test {

class MockChannel;
class MockLogin;

// Owns MSF framing, registration and heartbeat state on the fixture loop.
class MockMsf {
public:
    MockMsf(trantor::EventLoop* loop, MockChannel& channel, MockLogin& login);
    void start(std::uint64_t uin);
    void stop();
    // Read on the test thread after the event-loop stop barrier.
    void checkFrames() const {
        if (frameFailure_) std::rethrow_exception(frameFailure_);
    }
    std::uint16_t port() const noexcept { return port_; }

    void setRegisterMessage(std::string msg);
    void ignoreSsoHeartbeat(bool ignore) { ignoreHeartbeat_.store(ignore, std::memory_order_relaxed); }
    void ignoreHeartbeatAlive(bool ignore) { ignoreHeartbeatAlive_.store(ignore, std::memory_order_relaxed); }
    void setSsoHeartbeatInterval(std::uint64_t sec) { ssoHeartbeatIntervalResp_.store(sec, std::memory_order_relaxed); }
    void closeFirstRegistration() { closeFirstRegistration_.store(true, std::memory_order_relaxed); }
    void closeMsfConnection();
    void sendKickNt(std::int64_t uin, std::string title, std::string info);
    bool sawHeartbeatDevice() const noexcept { return validHeartbeatDevice_.load(std::memory_order_relaxed); }
    int infoSyncCount() const noexcept { return infoSyncCount_.load(std::memory_order_relaxed); }
    int ssoHeartbeatCount() const noexcept { return ssoHeartbeatCount_.load(std::memory_order_relaxed); }
    int unregisterCount() const noexcept { return unregisterCount_.load(std::memory_order_relaxed); }
    bool waitForSsoHeartbeat(std::chrono::milliseconds timeout);
    bool waitForRejectedRegistration(std::chrono::milliseconds timeout);

private:
    void handleMsfFrame(const trantor::TcpConnectionPtr& conn, std::span<const std::uint8_t> frame);

    trantor::EventLoop* loop_;
    MockChannel& channel_;
    MockLogin& login_;
    trantor::TcpServer msfServer_;
    std::uint16_t port_{0};
    std::uint64_t mockUin_{10001};
    std::mutex mutex_;
    std::condition_variable cv_;
    trantor::TcpConnectionPtr msfConn_;
    std::string msfBuf_;
    std::exception_ptr frameFailure_;
    std::atomic<bool> ignoreHeartbeat_{false};
    std::atomic<bool> ignoreHeartbeatAlive_{false};
    std::atomic<std::uint64_t> ssoHeartbeatIntervalResp_{270};
    std::atomic<bool> closeFirstRegistration_{false};
    std::atomic<bool> validHeartbeatDevice_{false};
    std::atomic<int> infoSyncCount_{0};
    std::atomic<int> rejectedRegistrations_{0};
    std::atomic<int> ssoHeartbeatCount_{0};
    std::atomic<int> unregisterCount_{0};
    std::string registerMessage_{"register success"};
};

} // namespace session_lifecycle_test
