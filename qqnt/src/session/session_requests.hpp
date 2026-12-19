#pragma once

#include "session_state.hpp"
#include "session_transport.hpp"

namespace deepsuki::qqnt::session::detail {

// Requests exposed by the public session API. General SSO dispatch may run
// from another thread; credential-dependent Highway operations run on the loop.
class SessionRequests {
public:
    SessionRequests(trantor::EventLoop* loop, const BotSessionConfig& config,
                    const SessionState& state, const SessionTransport& transport)
        : loop(loop), config(config), state(state), transport(transport) {}

    msf::SsoRequestId send(msf::SsoRequestOptions options, msf::SsoResponseCallback callback);
    void sendOneWay(msf::SsoRequestOptions options);
    void cancel(msf::SsoRequestId id);
    void sendHighwaySessionRequest(msf::SsoResponseCallback callback);
    void uploadHighway(BotSession::HighwayUploadRequest request,
                       std::function<void(std::expected<void, std::string>)> callback);

private:
    trantor::EventLoop* loop;
    const BotSessionConfig& config;
    const SessionState& state;
    const SessionTransport& transport;
};

} // namespace deepsuki::qqnt::session::detail
