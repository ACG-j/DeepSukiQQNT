#pragma once

#include "deepsuki/qqnt/msf/sso_transport.hpp"

#include <mutex>

namespace deepsuki::qqnt::session {
class SessionStore;

namespace detail {

// The loop installs and retires the transport. Public SSO dispatch may borrow
// shared ownership under the mutex; all other callers use the loop-only view.
class SessionTransport {
public:
    bool ensure(trantor::EventLoop* loop, const msf::SsoTransportConfig& config);
    std::shared_ptr<msf::SsoTransport> share() const;
    explicit operator bool() const noexcept { return transport_ != nullptr; }
    msf::SsoTransport* operator->() const noexcept { return transport_.get(); }
    void installCredentials(const SessionStore& store);
    void shutdown();

private:
    mutable std::mutex mutex_;
    std::shared_ptr<msf::SsoTransport> transport_;
};

// QR and registration use the same session login request slot, with the epoch
// deciding which completion is current. Lifecycle cancels it during teardown.
class LoginRequestSlot {
public:
    explicit LoginRequestSlot(const SessionTransport& transport) : transport_(transport) {}
    void send(msf::SsoRequestOptions options, msf::SsoResponseCallback complete);
    void forget() noexcept { id_ = 0; }
    void cancel();

private:
    const SessionTransport& transport_;
    msf::SsoRequestId id_{0};
};

} // namespace detail
} // namespace deepsuki::qqnt::session
