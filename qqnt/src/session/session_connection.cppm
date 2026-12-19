module;
#include <trantor/net/EventLoop.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

export module deepsuki.qqnt.session.session_connection;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.session_epoch;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;

export namespace deepsuki::qqnt::session::detail {

// Connect arbitration and reconnect backoff. Lifecycle chooses when to start
// or cancel; this object owns its timer and the reconnect snapshot.
class SessionConnection {
public:
    SessionConnection(trantor::EventLoop* loop, const BotSessionConfig& config,
                      BotSessionCallbacks& callbacks, const SessionEpoch& epoch,
                      const SessionState& state, const SessionTransport& transport)
        : loop(loop), config(config), callbacks(callbacks), epoch(epoch), state(state), transport(transport) {}

    bool qrConnectPending() const noexcept {
        return loginStartPending != 0 && loginStartPending == epoch.current();
    }
    void connectQr(std::uint64_t gen, msf::SsoConnectCallback onConnected);
    void connect(std::uint64_t gen, msf::SsoConnectCallback onConnected);
    void scheduleReconnect(std::uint64_t gen, const std::string& reason, std::function<void()> onConnected);
    void cancelReconnectTimer();
    void stopReconnect();
    void setReconnecting(bool value);
    bool isReconnecting() const noexcept { return reconnecting.load(std::memory_order_relaxed); }

private:
    trantor::EventLoop* loop;
    const BotSessionConfig& config;
    BotSessionCallbacks& callbacks;
    const SessionEpoch& epoch;
    const SessionState& state;
    const SessionTransport& transport;
    // Generation of the SSO connect currently in flight; 0 means none.
    std::uint64_t loginStartPending{0};
    std::atomic<bool> reconnecting{false};
    bool hasReconnectTimer{false};
    trantor::TimerId reconnectTimer{0};
    unsigned reconnectAttempts{0};
};

} // namespace deepsuki::qqnt::session::detail
