module;
#include <atomic>
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.msf.sso_transport;
import std;
import deepsuki.qqnt.msf.msf_client;
import deepsuki.qqnt.msf.sso_channel_manager;
import deepsuki.qqnt.msf.sso_credentials;
import deepsuki.qqnt.msf.sso_frame_codec;
import deepsuki.qqnt.msf.sso_pending_requests;
import deepsuki.qqnt.msf.sso_request_preparer;
import deepsuki.qqnt.sign.qsign_client;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.codec.service_frame;
#include "sso_transport_impl.hpp"

namespace deepsuki::qqnt::msf {
namespace {

std::int32_t initialSequenceSeed() {
    std::random_device rd;
    return static_cast<std::int32_t>(5000000u + (rd() % 2000000u));
}

} // namespace

SsoTransport::Impl::Impl(trantor::EventLoop* eventLoop, SsoTransportConfig cfg)
    : loop(eventLoop), config(std::move(cfg)), credentials(config.guid), pending(loop),
      channels(loop, config.signUrl, config.signApiKey, config.signTimeout, credentials.frames()),
      requestPreparer(config), sequence(initialSequenceSeed()) {}

std::int32_t SsoTransport::Impl::nextSeq() {
    std::int32_t cur = sequence.fetch_add(1, std::memory_order_relaxed);
    if (cur >= 9900000 || cur < 1) {
        std::int32_t expected = cur + 1;
        sequence.compare_exchange_strong(expected, 5000000, std::memory_order_relaxed);
    }
    return cur > 0 ? cur : 5000000;
}

void SsoTransport::Impl::stopHeartbeat() {
    if (hasHeartbeatTimer) {
        loop->invalidateTimer(heartbeatTimer);
        hasHeartbeatTimer = false;
    }
    if (hasHeartbeatAckTimer) {
        loop->invalidateTimer(heartbeatAckTimer);
        hasHeartbeatAckTimer = false;
    }
    pendingHeartbeatSeq.reset();
}

void SsoTransport::Impl::stopConnectTimer() {
    if (hasConnectTimer) {
        loop->invalidateTimer(connectTimer);
        hasConnectTimer = false;
    }
}

void SsoTransport::Impl::startHeartbeat() {
    stopHeartbeat();
    if (config.heartbeatInterval.count() <= 0) {
        return;
    }
    const double seconds = static_cast<double>(config.heartbeatInterval.count()) / 1000.0;
    const std::weak_ptr<Impl> weak = shared_from_this();
    hasHeartbeatTimer = true;
    heartbeatTimer = loop->runEvery(seconds, [weak] {
        if (auto self = weak.lock()) {
            self->sendHeartbeatAlive();
        }
    });
}

void SsoTransport::Impl::sendHeartbeatAlive() {
    if (state != State::Connected || !msf) return;
    const std::int32_t hbSeq = nextSeq();
    if (!pendingHeartbeatSeq && config.heartbeatTimeout.count() > 0) {
        pendingHeartbeatSeq = hbSeq;
        const double timeoutSec = static_cast<double>(config.heartbeatTimeout.count()) / 1000.0;
        const std::weak_ptr<Impl> weak = shared_from_this();
        hasHeartbeatAckTimer = true;
        heartbeatAckTimer = loop->runAfter(timeoutSec, [weak, hbSeq] {
            auto self = weak.lock();
            if (!self || self->state != State::Connected) return;
            if (self->pendingHeartbeatSeq && *self->pendingHeartbeatSeq == hbSeq) {
                self->hasHeartbeatAckTimer = false;
                self->pendingHeartbeatSeq.reset();
                self->handleDisconnect("msf: heartbeat timeout");
            }
        });
    }
    msf->send(credentials.frames().heartbeat(hbSeq));
}

void SsoTransport::Impl::handleDisconnect(const std::string& reason) {
    if (state == State::Disconnected || state == State::Idle) {
        return;
    }
    const bool wasConnecting = (state == State::Connecting);
    state = State::Disconnected;
    stopConnectTimer();
    stopHeartbeat();
    if (msf) {
        msf->stop();
    }
    channels.cancelAll();
    if (wasConnecting && connectCallback) {
        auto cb = std::move(connectCallback);
        connectCallback = {};
        cb(reason);
    }
    pending.failAll(SsoError::Kind::Transport, reason, channels.signer());
    if (disconnectCallback) {
        disconnectCallback(reason);
    }
}

void SsoTransport::Impl::shutdown() {
    state = State::Disconnected;
    stopConnectTimer();
    stopHeartbeat();
    connectCallback = {};
    pushCallback = {};
    disconnectCallback = {};
    channelRequestsCallback = {};
    pending.discard();
    channels.shutdown();
    if (msf) {
        msf->stop();
        msf.reset();
    }
    credentials.clearSecrets();
}

void SsoTransport::Impl::handleFrame(std::vector<std::uint8_t> frame) {
    if (state != State::Connected) {
        return;
    }
    auto sso = credentials.frames().decode(frame);
    if (!sso) return;
    if (pending.complete(*sso)) return;

    if (sso->command == "Heartbeat.Alive") {
        pendingHeartbeatSeq.reset();
        if (hasHeartbeatAckTimer) {
            loop->invalidateTimer(heartbeatAckTimer);
            hasHeartbeatAckTimer = false;
        }
        if (sso->retcode != 0) {
            handleDisconnect("msf: heartbeat rejected (retcode=" +
                             std::to_string(sso->retcode) + ")");
        }
        return;
    }
    if (pushCallback) {
        pushCallback(std::move(*sso));
    }
}

void SsoTransport::Impl::transmit(const SsoRequestOptions& options, std::int32_t seq,
                                  const codec::SecInfo& secInfo) {
    if (state != State::Connected || !msf) {
        return;
    }
    if (options.encrypt == codec::EncryptType::D2Key && !credentials.hasCredentials()) {
        pending.fail(seq, {SsoError::Kind::MissingCredentials,
                           "sso: credentials cleared before transmit"});
        return;
    }
    auto outer = credentials.frames().encode(options, seq, secInfo, config.profile);
    if (outer.empty()) {
        pending.fail(seq, {SsoError::Kind::InvalidRequest,
                           "sso: failed to build service frame"});
        return;
    }
    msf->send(std::move(outer));
}

void SsoTransport::Impl::dispatchRequest(SsoRequestId id, SsoRequestOptions options,
                                         SsoResponseCallback callback) {
    const bool oneWay = !callback;
    auto prepared = requestPreparer.prepare(
        options, state == State::Connected && static_cast<bool>(msf),
        credentials.hasCredentials(), oneWay, [this] { return nextSeq(); },
        [this](std::int32_t seq) { return pending.contains(seq); });
    if (!prepared) {
        if (callback) callback(std::unexpected(prepared.error()));
        return;
    }

    const std::int32_t seq = prepared->sequence;
    if (!prepared->oneWay) {
        const std::weak_ptr<Impl> weak = shared_from_this();
        pending.add(id, seq, options.command, prepared->timeout, std::move(callback),
                   [weak, seq] {
                       if (auto self = weak.lock()) {
                           self->pending.expire(seq, self->channels.signer());
                       }
                   });
    }

    if (!prepared->needsSign) {
        transmit(options, seq, {});
        return;
    }

    const std::weak_ptr<Impl> weak = shared_from_this();
    const auto signId = channels.sign(
        options, seq,
        [weak, seq, oneWay, options](std::expected<sign::QSignResult, std::string> signedRes) {
            auto self = weak.lock();
            if (!self || self->state != State::Connected) return;
            if (!oneWay) {
                if (!self->pending.setSignId(seq, 0)) return;
                if (!signedRes) {
                    self->pending.fail(seq, {SsoError::Kind::Signing, signedRes.error()});
                    return;
                }
            } else if (!signedRes) {
                return;
            }
            if (!signedRes->channelRequests.empty() && self->channelRequestsCallback) {
                self->channelRequestsCallback(std::move(signedRes->channelRequests));
            }
            codec::SecInfo sec;
            sec.sign = std::move(signedRes->sign);
            sec.token = std::move(signedRes->token);
            sec.extra = std::move(signedRes->extra);
            self->transmit(options, seq, sec);
        });
    if (!oneWay) pending.setSignId(seq, signId);
}

SsoTransport::SsoTransport(trantor::EventLoop* loop, SsoTransportConfig config)
    : impl_(std::make_shared<Impl>(loop, std::move(config))) {}

SsoTransport::~SsoTransport() {
    auto impl = std::move(impl_);
    if (impl->loop->isInLoopThread()) {
        impl->shutdown();
        return;
    }
    std::promise<void> finished;
    auto done = finished.get_future();
    impl->loop->runInLoop([impl, &finished] {
        impl->shutdown();
        impl->loop->queueInLoop([impl, &finished] { finished.set_value(); });
    });
    done.wait();
}

} // namespace deepsuki::qqnt::msf
