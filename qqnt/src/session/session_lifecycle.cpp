module;
// MinGW needs the header here to emit make_shared's tag as COMDAT.
#include <memory>

module deepsuki.qqnt.session.session_lifecycle;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.sign.qsign_types;
import deepsuki.qqnt.session.qr_login_state;

namespace deepsuki::qqnt::session::detail {
namespace {

bool loginActive(QrLoginState state) {
    return state == QrLoginState::WaitingForScan || state == QrLoginState::WaitingForConfirmation ||
           state == QrLoginState::Confirmed || state == QrLoginState::Authenticated ||
           state == QrLoginState::Online;
}

} // namespace

void SessionLifecycle::attach() {
    auto weak = epoch.weak(this);
    registration.setTransportLostHandler([weak](std::string reason) {
        if (auto self = weak.lock()) self->handleTransportDisconnect(std::move(reason));
    });
    ensureTransport();
}

void SessionLifecycle::ensureTransport() {
    if (!transport.ensure(loop, config.transport)) return;
    const auto weak = epoch.weak(this);
    transport->setPushCallback([weak](codec::SsoResponse pkt) {
        if (auto self = weak.lock()) self->handlePush(std::move(pkt));
    });
    transport->setDisconnectCallback([weak](std::string reason) {
        if (auto self = weak.lock()) self->handleTransportDisconnect(std::move(reason));
    });
    transport->setChannelRequestsCallback([weak](std::vector<sign::SecurityChannelRequest> reqs) {
        if (auto self = weak.lock()) {
            self->channel.relayChannelRequests(self->epoch.current(), std::move(reqs));
        }
    });
}

void SessionLifecycle::prepareLogin(QrLoginState previous, bool userInitiated) {
    connection.stopReconnect();
    if (previous != QrLoginState::Idle) state.reset();
    qr.stopLoginTimers();
    heartbeat.stopSsoHeartbeat();
    qr.clearEphemeral();
    state.clearIdentity();
    channel.forgetActive();
    channel.clearDeferred();
    channel.resetSupport();
    registration.setUserInitiated(userInitiated);
}

void SessionLifecycle::startQrLogin() {
    const auto st = state.state();
    if (connection.qrConnectPending()) {
        // A second click or tab must not abort the SSO connect already in
        // flight; the first attempt will report its own result.
        return;
    }
    if (loginActive(st)) {
        if (callbacks.onLoginResult) callbacks.onLoginResult(false, -1, "session: login already active");
        return;
    }
    prepareLogin(st, true);
    const auto gen = epoch.advance();
    ensureTransport();
    transport->clearCredentials();
    const auto weak = epoch.weak(this);
    connection.connectQr(gen, [weak, gen](std::string err) {
        auto self = weak.lock();
        if (!self) return;
        if (!err.empty()) {
            self->qr.failLogin(-1, "msf connect failed: " + err, false);
            return;
        }
        const auto qrWeak = self->epoch.weak(&self->qr);
        self->channel.syncSecurityChannelThen(gen, "0", [qrWeak, gen] {
            if (auto ready = qrWeak.lock()) ready->requestQrCode(gen);
        });
    });
}

void SessionLifecycle::startWithCredentials(std::uint64_t uin, std::string uid,
    std::span<const std::uint8_t> a2, std::span<const std::uint8_t> d2,
    std::span<const std::uint8_t, 16> d2Key) {
    const auto st = state.state();
    if (loginActive(st)) {
        if (callbacks.onLoginResult) callbacks.onLoginResult(false, -1, "session: already active");
        return;
    }
    if (uin == 0) {
        if (callbacks.onLoginResult) callbacks.onLoginResult(false, -1, "session: invalid UIN");
        return;
    }
    prepareLogin(st, false);
    if (!state.restoreTickets(uin, std::move(uid), a2, d2, d2Key)) {
        if (callbacks.onLoginResult) callbacks.onLoginResult(false, -1, "session: invalid tickets");
        return;
    }
    const auto prev = state.state();
    if (!state.restoreAuthenticated()) {
        state.clearIdentity();
        if (callbacks.onLoginResult) callbacks.onLoginResult(false, -1, "session: could not enter Authenticated");
        return;
    }
    const auto gen = epoch.advance();
    ensureTransport();
    transport.installCredentials(state.store());
    state.publish(prev);
    const auto weak = epoch.weak(this);
    connection.connect(gen, [weak, gen](std::string err) {
        auto self = weak.lock();
        if (!self) return;
        if (!err.empty()) {
            self->handleTransportDisconnect("msf connect failed: " + err);
            return;
        }
        self->registration.registerSession(gen);
    });
}

void SessionLifecycle::handlePush(codec::SsoResponse pkt) {
    if (pkt.command == "trpc.qq_new_tech.status_svc.StatusService.KickNT") {
        auto kick = protocol::parseKickNtNotice(pkt.payload);
        const std::string title = kick ? kick->tipsTitle : "Kicked";
        const std::string info = kick ? kick->tipsInfo : "Session kicked by server";
        if (kick && callbacks.onDiagnostic) {
            callbacks.onDiagnostic("warn", kick->isSameDevice ? "下线通知的同设备标记：是" : "下线通知的同设备标记：否");
        }
        heartbeat.stopSsoHeartbeat();
        connection.stopReconnect();
        qr.stopLoginTimers();
        qr.clearEphemeral();
        channel.forgetActive();
        channel.clearDeferred();
        epoch.advance();
        const auto prev = state.state();
        if (prev == QrLoginState::Online || prev == QrLoginState::Authenticated) {
            if (transport) {
                transport->sendOneWay({
                    .command = "trpc.qq_new_tech.status_svc.StatusService.UnRegister",
                    .payload = protocol::buildSsoUnregisterRequest(),
                    .protocol = codec::ServiceProtocol::Protocol12,
                    .encrypt = codec::EncryptType::D2Key,
                });
            }
        }
        state.reset();
        state.clearIdentity();
        if (transport) {
            transport->closeSecurityChannelSession();
            transport->clearCredentials();
        }
        state.publish(prev);
        if (callbacks.onOffline) callbacks.onOffline("kicked", title, info);
        return;
    }
    if (callbacks.onPushPacket) callbacks.onPushPacket(std::move(pkt));
}

void SessionLifecycle::handleTransportDisconnect(std::string reason) {
    qr.stopLoginTimers();
    heartbeat.stopSsoHeartbeat();
    qr.clearEphemeral();
    request.forget();
    channel.forgetActive();
    channel.clearDeferred();
    const auto cur = state.state();
    if (config.autoReconnect && state.store().hasCredentials() &&
        (cur == QrLoginState::Online || cur == QrLoginState::Authenticated || connection.isReconnecting())) {
        connection.cancelReconnectTimer();
        const auto gen = epoch.advance();
        state.reset();
        if (!state.restoreAuthenticated()) {
            connection.stopReconnect();
            state.clearIdentity();
            if (transport) transport->clearCredentials();
            state.publish(cur);
            if (callbacks.onOffline) callbacks.onOffline("disconnected", "Disconnected", reason);
            return;
        }
        connection.setReconnecting(true);
        state.publish(cur);
        if (cur == QrLoginState::Online && callbacks.onOffline) {
            callbacks.onOffline("disconnected", "Disconnected", reason);
        }
        const auto weak = epoch.weak(&registration);
        connection.scheduleReconnect(gen, reason, [weak, gen] {
            if (auto ready = weak.lock()) ready->registerSession(gen);
        });
        return;
    }
    if (cur == QrLoginState::Online) {
        epoch.advance();
        state.reset();
        state.publish(cur);
        if (callbacks.onOffline) callbacks.onOffline("disconnected", "Disconnected", reason);
    } else if (loginActive(cur)) {
        epoch.advance();
        if (cur == QrLoginState::Authenticated) state.reset();
        else state.failPendingLogin();
        state.publish(cur);
        if (callbacks.onLoginResult) callbacks.onLoginResult(false, -1, std::move(reason));
    }
}

void SessionLifecycle::cancel() {
    channel.clearDeferred();
    const bool wasReconnecting = connection.isReconnecting();
    connection.stopReconnect();
    epoch.advance();
    qr.stopLoginTimers();
    request.cancel();
    qr.clearEphemeral();
    const auto prev = state.state();
    if (wasReconnecting) {
        state.reset();
        state.clearIdentity();
        if (transport) {
            transport->clearCredentials();
            transport->disconnect();
        }
        state.publish(prev);
        return;
    }
    if (prev == QrLoginState::WaitingForScan || prev == QrLoginState::WaitingForConfirmation ||
        prev == QrLoginState::Confirmed) {
        state.cancel();
        if (transport && !state.store().hasCredentials()) transport->clearCredentials();
        state.publish(prev);
        if (callbacks.onLoginResult) callbacks.onLoginResult(false, -1, "login cancelled");
    }
}

void SessionLifecycle::finishLogout(QrLoginState prev, std::string message, const std::function<void()>& finish) {
    state.reset();
    state.clearIdentity();
    if (transport) {
        transport->clearCredentials();
        transport->disconnect();
        transport->closeSecurityChannelSession();
    }
    state.publish(prev);
    if (prev == QrLoginState::Online && callbacks.onOffline) {
        callbacks.onOffline("logout", "Logout", std::move(message));
    }
    finish();
}

void SessionLifecycle::logout(std::function<void()> after) {
    connection.stopReconnect();
    epoch.advance();
    qr.stopLoginTimers();
    heartbeat.stopSsoHeartbeat();
    request.cancel();
    qr.clearEphemeral();
    channel.forgetActive();
    channel.clearDeferred();
    const auto prev = state.state();
    auto done = std::make_shared<std::function<void()>>(std::move(after));
    auto finish = [done] {
        if (!done || !*done) return;
        auto fn = std::move(*done);
        *done = nullptr;
        fn();
    };
    if (prev == QrLoginState::Online && transport) {
        const auto weak = epoch.weak(this);
        const auto logoutGen = epoch.current();
        msf::SsoRequestOptions opts;
        opts.command = "trpc.qq_new_tech.status_svc.StatusService.UnRegister";
        opts.payload = protocol::buildSsoUnregisterRequest();
        opts.protocol = codec::ServiceProtocol::Protocol12;
        opts.encrypt = codec::EncryptType::D2Key;
        opts.timeout = std::chrono::seconds{5};
        transport->sendRequest(std::move(opts), [weak, logoutGen, prev, finish](auto resp) {
            auto self = weak.lock();
            if (!self || self->epoch.current() != logoutGen) return;
            std::string msg = "logout";
            if (resp && resp->retcode == 0) {
                if (auto r = protocol::parseSsoUnregisterResponse(resp->payload)) msg = *r;
            }
            self->finishLogout(prev, std::move(msg), finish);
        });
        return;
    }
    finishLogout(prev, "disconnected", finish);
}

void SessionLifecycle::shutdown() {
    connection.stopReconnect();
    epoch.advance();
    qr.stopLoginTimers();
    heartbeat.stopSsoHeartbeat();
    request.forget();
    channel.forgetActive();
    callbacks = {};
    qr.clearEphemeral();
    state.reset();
    state.clearIdentity();
    transport.shutdown();
    state.syncSnapshot();
}

} // namespace deepsuki::qqnt::session::detail
