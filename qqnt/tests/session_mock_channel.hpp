#pragma once

#include <nlohmann/json_fwd.hpp>
#include <trantor/net/TcpConnection.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>

#include "deepsuki/qqnt/codec/service_frame.hpp"

namespace session_lifecycle_test {

// Owns the O3 request and completion scenario shared by the two listeners.
class MockChannel {
public:
    explicit MockChannel(trantor::EventLoop* loop) : loop_(loop) {}

    void enableMockChannel(bool enabled) { mockChannelEnabled_.store(enabled, std::memory_order_relaxed); }
    void enableEarlyA2() { earlyA2Enabled_.store(true, std::memory_order_relaxed); }
    std::string signBody(const nlohmann::json& request) const;
    void handleHttp(const trantor::TcpConnectionPtr& conn, std::string_view requestLine,
                    const nlohmann::json& request, std::uint64_t expectedUin);

    // Reports whether this SSO command belongs to the channel; MSF encodes the reply.
    bool observeSso(std::string_view cmd, const deepsuki::qqnt::codec::ServiceFrame& svc,
                    std::span<const std::uint8_t> bodySpan);
    void noteLoginReply() { loginResponseSent_ = true; }
    void noteRegistration();

    bool earlyA2Authenticated() const { return earlyA2Authenticated_.load(std::memory_order_relaxed); }
    bool earlyReportAuthenticated() const { return earlyReportAuthenticated_.load(std::memory_order_relaxed); }
    bool registeredBeforeSecurityCompletion() const {
        return registerBeforeSecurityComplete_.load(std::memory_order_relaxed);
    }
    bool waitForEarlyA2Completion(std::chrono::milliseconds timeout) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [&] { return earlyA2Completed_.load(std::memory_order_relaxed); });
    }
    bool sawPreChannelSso() const noexcept { return preChannelSsoOk_.load(std::memory_order_relaxed); }
    bool sawPostChannelSso() const noexcept { return postChannelSsoOk_.load(std::memory_order_relaxed); }
    bool preChannelCompleted() const noexcept { return preChannelCompleted_.load(std::memory_order_relaxed); }
    bool postChannelCompleted() const noexcept { return postChannelCompleted_.load(std::memory_order_relaxed); }
    bool postChannelUinMatched() const noexcept { return postChannelUinMatched_.load(std::memory_order_relaxed); }
    bool channelClosed() const noexcept { return channelClosed_.load(std::memory_order_relaxed); }
    bool waitForChannelClose(std::chrono::milliseconds timeout) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [&] {
            return channelClosed_.load(std::memory_order_relaxed);
        });
    }
    bool waitForChannelCompletions(std::chrono::milliseconds timeout) {
        std::unique_lock lock(mutex_);
        return cv_.wait_for(lock, timeout, [&] {
            return preChannelCompleted_.load(std::memory_order_relaxed) &&
                   postChannelCompleted_.load(std::memory_order_relaxed);
        });
    }

private:
    trantor::EventLoop* loop_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool loginResponseSent_{false}; // Only read and written on the loop.
    std::atomic<bool> mockChannelEnabled_{false};
    std::atomic<bool> earlyA2Enabled_{false};
    std::atomic<bool> earlyA2Authenticated_{false};
    std::atomic<bool> earlyA2Completed_{false};
    std::shared_ptr<std::atomic<bool>> earlyReportCompleted_{std::make_shared<std::atomic<bool>>(false)};
    std::atomic<bool> earlyReportAuthenticated_{false};
    std::atomic<bool> registerBeforeSecurityComplete_{false};
    std::atomic<bool> sentPreChannelReq_{false};
    std::atomic<bool> sentPostChannelReq_{false};
    std::atomic<bool> preChannelSsoOk_{false};
    std::atomic<bool> postChannelSsoOk_{false};
    std::atomic<bool> preChannelCompleted_{false};
    std::atomic<bool> postChannelCompleted_{false};
    std::atomic<bool> postChannelUinMatched_{false};
    std::atomic<bool> channelClosed_{false};
};

} // namespace session_lifecycle_test
