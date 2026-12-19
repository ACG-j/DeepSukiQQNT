#pragma once

#include "session_epoch.hpp"
#include "session_state.hpp"
#include "session_transport.hpp"

#include <trantor/net/EventLoop.h>

namespace deepsuki::qqnt::session::detail {

class SessionChannel;

// Owns online SSO heartbeat timing and failure accounting; channel polling
// starts/stops with the same online lifetime but retains its own state.
class SessionHeartbeat {
public:
    SessionHeartbeat(trantor::EventLoop* loop, const BotSessionConfig& config,
                     BotSessionCallbacks& callbacks, const SessionEpoch& epoch,
                     const SessionState& state, const SessionTransport& transport,
                     SessionChannel& channel)
        : loop(loop), config(config), callbacks(callbacks), epoch(epoch), state(state),
          transport(transport), channel(channel) {}

    void startSsoHeartbeat(std::uint64_t gen);
    void stopSsoHeartbeat();

private:
    void scheduleSsoHeartbeatTimer(std::uint64_t gen, std::uint64_t intervalSec);
    void sendSsoHeartbeatOnce();
    trantor::EventLoop* loop;
    const BotSessionConfig& config;
    BotSessionCallbacks& callbacks;
    const SessionEpoch& epoch;
    const SessionState& state;
    const SessionTransport& transport;
    SessionChannel& channel;
    bool hasSsoHeartbeatTimer{false};
    trantor::TimerId ssoHeartbeatTimer{0};
    std::uint64_t activeSsoHeartbeatSec{0};
    bool ssoHeartbeatPending{false};
    unsigned ssoHeartbeatFailures{0};
};

} // namespace deepsuki::qqnt::session::detail
