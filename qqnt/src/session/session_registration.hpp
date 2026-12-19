#pragma once

#include "session_epoch.hpp"
#include "session_state.hpp"
#include "session_transport.hpp"

#include <trantor/net/EventLoop.h>

namespace deepsuki::qqnt::session::detail {

class SessionChannel;
class SessionConnection;
class SessionHeartbeat;

// Owns SsoInfoSync registration policy. Registration uses the same in-flight
// login request slot as QR exchange; only confirmed registration enters Online.
class SessionRegistration {
public:
    SessionRegistration(const BotSessionConfig& config, BotSessionCallbacks& callbacks,
                        const SessionEpoch& epoch, SessionState& state, const SessionTransport& transport,
                        LoginRequestSlot& request, SessionConnection& connection, SessionChannel& channel,
                        SessionHeartbeat& heartbeat)
        : config(config), callbacks(callbacks), epoch(epoch), state(state), transport(transport),
          request(request), connection(connection), channel(channel), heartbeat(heartbeat) {}

    // A NotConnected completion has no new disconnect notification from the
    // transport. Route that specific event to the session lifecycle as well.
    void setTransportLostHandler(std::function<void(std::string)> handler) { transportLost = std::move(handler); }
    void setUserInitiated(bool value) { registerTriggeredByUser = value; }
    void registerSession(std::uint64_t gen);

private:
    void sendRegisterSessionRequest(std::uint64_t gen);
    const BotSessionConfig& config;
    BotSessionCallbacks& callbacks;
    const SessionEpoch& epoch;
    SessionState& state;
    const SessionTransport& transport;
    LoginRequestSlot& request;
    SessionConnection& connection;
    SessionChannel& channel;
    SessionHeartbeat& heartbeat;
    std::function<void(std::string)> transportLost;
    bool registerTriggeredByUser{false};
};

} // namespace deepsuki::qqnt::session::detail
