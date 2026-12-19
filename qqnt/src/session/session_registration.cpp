module deepsuki.qqnt.session.session_registration;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.session.qr_login_state;

namespace deepsuki::qqnt::session::detail {

void SessionRegistration::registerSession(std::uint64_t gen) {
    if (gen != epoch.current() || state.state() != QrLoginState::Authenticated || !transport) {
        return;
    }
    channel.relayAuthenticatedRequests(gen);
    const std::weak_ptr<SessionRegistration> weak = epoch.weak(this);
    channel.syncSecurityChannelThen(gen, std::to_string(state.store().uin()), [weak, gen] {
        if (auto self = weak.lock()) {
            self->sendRegisterSessionRequest(gen);
        }
    });
}

void SessionRegistration::sendRegisterSessionRequest(std::uint64_t gen) {
    if (gen != epoch.current() || state.state() != QrLoginState::Authenticated || !transport) {
        return;
    }
    const std::weak_ptr<SessionRegistration> weak = epoch.weak(this);
    if (channel.waitForRequests([weak](std::uint64_t readyGen) {
            if (auto self = weak.lock()) self->sendRegisterSessionRequest(readyGen);
        })) return;
    msf::SsoRequestOptions opts;
    opts.command = "trpc.msg.register_proxy.RegisterProxy.SsoInfoSync";
    opts.payload = protocol::buildSsoInfoSyncRequest(
        config.transport.profile, state.store().device(), 0, registerTriggeredByUser && !connection.isReconnecting());
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;

    request.send(
        std::move(opts),
        [weak, gen](std::expected<codec::SsoResponse, msf::SsoError> resp) {
            auto self = weak.lock();
            if (!self || gen != self->epoch.current()) return;
            self->request.forget();
            if (!resp && self->config.autoReconnect && self->state.store().hasCredentials() &&
                (resp.error().kind == msf::SsoError::Kind::Transport ||
                 resp.error().kind == msf::SsoError::Kind::NotConnected ||
                 resp.error().kind == msf::SsoError::Kind::Timeout)) {
                self->connection.setReconnecting(true);
                if (resp.error().kind == msf::SsoError::Kind::NotConnected) {
                    self->transportLost(resp.error().message);
                } else {
                    self->transport->disconnect();
                }
                return;
            }
            if (self->connection.isReconnecting() &&
                (!resp || resp->retcode != 0 ||
                 !protocol::parseSsoInfoSyncResponse(resp->payload).value_or(
                     protocol::SsoInfoSyncResult{}).registered)) {
                if (!resp && resp.error().kind == msf::SsoError::Kind::Cancelled) return;
                if (!resp && resp.error().kind == msf::SsoError::Kind::NotConnected) {
                    self->transportLost(resp.error().message);
                } else {
                    self->transport->disconnect();
                }
                return;
            }
            // Must remain in Authenticated (never Online) if registration fails.
            if (!resp) {
                if (resp.error().kind == msf::SsoError::Kind::Cancelled) return;
                if (self->callbacks.onLoginResult) {
                    self->callbacks.onLoginResult(false, -1,
                                                  "registration failed: " + resp.error().message);
                }
                return;
            }
            if (resp->retcode != 0) {
                if (self->callbacks.onLoginResult) {
                    self->callbacks.onLoginResult(false, resp->retcode,
                                                  "registration SSO error: " + resp->extra);
                }
                return;
            }
            auto parsed = protocol::parseSsoInfoSyncResponse(resp->payload);
            if (!parsed) {
                if (self->callbacks.onLoginResult) {
                    self->callbacks.onLoginResult(false, -1, parsed.error());
                }
                return;
            }
            if (!parsed->registered) {
                if (self->callbacks.onLoginResult) {
                    self->callbacks.onLoginResult(
                        false, -1, "registration rejected: " + parsed->message);
                }
                return;
            }

            const auto prev = self->state.state();
            if (!self->state.registrationSucceeded()) {
                return;
            }
            self->registerTriggeredByUser = false;
            self->connection.stopReconnect();
            self->state.publish(prev);
            self->heartbeat.startSsoHeartbeat(gen);
            if (self->callbacks.onLoginResult) {
                self->callbacks.onLoginResult(true, 0, parsed->message);
            }
            if (self->callbacks.onOnline) {
                self->callbacks.onOnline();
            }
        });
}

} // namespace deepsuki::qqnt::session::detail
