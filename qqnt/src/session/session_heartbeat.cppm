module;
#include <trantor/net/EventLoop.h>
#include <cstdint>

export module deepsuki.qqnt.session.session_heartbeat;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.session_epoch;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;
import deepsuki.qqnt.session.session_channel;

export namespace deepsuki::qqnt::session::detail {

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
