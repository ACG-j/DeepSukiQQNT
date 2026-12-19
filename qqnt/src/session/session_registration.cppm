module;
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

export module deepsuki.qqnt.session.session_registration;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.session_epoch;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;
import deepsuki.qqnt.session.session_channel;
import deepsuki.qqnt.session.session_connection;
import deepsuki.qqnt.session.session_heartbeat;

export namespace deepsuki::qqnt::session::detail {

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
