module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstdint>
#include <functional>
#include <span>
#include <string>

export module deepsuki.qqnt.session.session_lifecycle;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.session_epoch;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;
import deepsuki.qqnt.session.session_channel;
import deepsuki.qqnt.session.session_connection;
import deepsuki.qqnt.session.session_heartbeat;
import deepsuki.qqnt.session.session_qr_login;
import deepsuki.qqnt.session.session_registration;

export namespace deepsuki::qqnt::session::detail {

// The loop's lifecycle coordinator. It owns invalidation order and decides
// which connection/login/online operations must stop, without owning their
// timers, request IDs or protocol-specific state.
class SessionLifecycle {
public:
    SessionLifecycle(trantor::EventLoop* loop, const BotSessionConfig& config,
                     BotSessionCallbacks& callbacks, SessionEpoch& epoch, SessionState& state,
                     SessionTransport& transport, LoginRequestSlot& request, SessionConnection& connection,
                     SessionChannel& channel, SessionHeartbeat& heartbeat, SessionRegistration& registration,
                     SessionQrLogin& qr)
        : loop(loop), config(config), callbacks(callbacks), epoch(epoch), state(state), transport(transport),
          request(request), connection(connection), channel(channel), heartbeat(heartbeat),
          registration(registration), qr(qr) {}

    void attach();
    void startQrLogin();
    void startWithCredentials(std::uint64_t uin, std::string uid, std::span<const std::uint8_t> a2,
                              std::span<const std::uint8_t> d2, std::span<const std::uint8_t, 16> d2Key);
    void cancel();
    void logout(std::function<void()> after);
    void shutdown();

private:
    void ensureTransport();
    void handlePush(codec::SsoResponse pkt);
    void handleTransportDisconnect(std::string reason);
    void finishLogout(QrLoginState prev, std::string message, const std::function<void()>& finish);
    void prepareLogin(QrLoginState previous, bool userInitiated);
    trantor::EventLoop* loop;
    const BotSessionConfig& config;
    BotSessionCallbacks& callbacks;
    SessionEpoch& epoch;
    SessionState& state;
    SessionTransport& transport;
    LoginRequestSlot& request;
    SessionConnection& connection;
    SessionChannel& channel;
    SessionHeartbeat& heartbeat;
    SessionRegistration& registration;
    SessionQrLogin& qr;
};

} // namespace deepsuki::qqnt::session::detail
