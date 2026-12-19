module;
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.session.session_heartbeat;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.session.qr_login_state;

namespace deepsuki::qqnt::session::detail {

void SessionHeartbeat::stopSsoHeartbeat() {
    if (hasSsoHeartbeatTimer) {
        loop->invalidateTimer(ssoHeartbeatTimer);
        hasSsoHeartbeatTimer = false;
    }
    activeSsoHeartbeatSec = 0;
    ssoHeartbeatPending = false;
    ssoHeartbeatFailures = 0;
    channel.stopChannelPoll();
}

void SessionHeartbeat::scheduleSsoHeartbeatTimer(std::uint64_t gen, std::uint64_t intervalSec) {
    if (hasSsoHeartbeatTimer) {
        loop->invalidateTimer(ssoHeartbeatTimer);
        hasSsoHeartbeatTimer = false;
    }
    activeSsoHeartbeatSec = intervalSec;
    if (intervalSec == 0) {
        return;
    }
    const std::weak_ptr<SessionHeartbeat> weak = epoch.weak(this);
    hasSsoHeartbeatTimer = true;
    ssoHeartbeatTimer = loop->runEvery(static_cast<double>(intervalSec), [weak, gen] {
        auto self = weak.lock();
        if (!self || gen != self->epoch.current() ||
            self->state.state() != QrLoginState::Online) {
            return;
        }
        self->sendSsoHeartbeatOnce();
    });
}

void SessionHeartbeat::startSsoHeartbeat(std::uint64_t gen) {
    stopSsoHeartbeat();
    channel.startChannelPoll(gen);
    if (!config.transport.profile.usesSsoHeartbeat) return;
    sendSsoHeartbeatOnce();
    if (config.ssoHeartbeatInterval.count() <= 0) {
        return;
    }
    scheduleSsoHeartbeatTimer(
        gen, static_cast<std::uint64_t>(config.ssoHeartbeatInterval.count()));
}

void SessionHeartbeat::sendSsoHeartbeatOnce() {
    if (!transport || state.state() != QrLoginState::Online || ssoHeartbeatPending) return;
    msf::SsoRequestOptions opts;
    opts.command = "trpc.qq_new_tech.status_svc.StatusService.SsoHeartBeat";
    opts.payload = protocol::buildSsoHeartBeatRequest();
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    ssoHeartbeatPending = true;
    const auto gen = epoch.current();
    const std::weak_ptr<SessionHeartbeat> weak = epoch.weak(this);
    transport->sendRequest(std::move(opts), [weak, gen](auto resp) {
        auto self = weak.lock();
        if (!self || gen != self->epoch.current() || self->state.state() != QrLoginState::Online) return;
        self->ssoHeartbeatPending = false;
        if (resp && resp->retcode == 0) {
            if (auto hbInterval = protocol::parseSsoHeartBeatResponse(resp->payload)) {
                self->ssoHeartbeatFailures = 0;
                if (*hbInterval > 0 && self->config.ssoHeartbeatInterval.count() > 0) {
                    const auto adapted = std::clamp<std::uint64_t>(*hbInterval, 15, 600);
                    if (adapted != self->activeSsoHeartbeatSec) {
                        self->scheduleSsoHeartbeatTimer(gen, adapted);
                    }
                }
                return;
            }
        }
        if (!resp && resp.error().kind == msf::SsoError::Kind::Cancelled) return;
        ++self->ssoHeartbeatFailures;
        if (self->callbacks.onDiagnostic) self->callbacks.onDiagnostic("warn", "会话心跳失败，连续次数：" + std::to_string(self->ssoHeartbeatFailures));
        if (self->ssoHeartbeatFailures >= 2) self->transport->disconnect();
    });
}

} // namespace deepsuki::qqnt::session::detail
