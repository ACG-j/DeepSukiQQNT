module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <expected>
#include <functional>
#include <string>

export module deepsuki.qqnt.session.session_requests;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;

export namespace deepsuki::qqnt::session::detail {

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
    void uploadHighway(HighwayUploadRequest request,
                       std::function<void(std::expected<void, std::string>)> callback);

private:
    trantor::EventLoop* loop;
    const BotSessionConfig& config;
    const SessionState& state;
    const SessionTransport& transport;
};

} // namespace deepsuki::qqnt::session::detail
