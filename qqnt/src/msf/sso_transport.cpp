module;
#include <atomic>
#include <openssl/crypto.h>
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.msf.sso_transport;
import std;
import deepsuki.qqnt.msf.msf_client;
import deepsuki.qqnt.msf.sso_frame_codec;
import deepsuki.qqnt.msf.sso_pending_requests;
import deepsuki.qqnt.sign.qsign_client;
import deepsuki.qqnt.sign.whitelist;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.codec.service_frame;

namespace deepsuki::qqnt::msf {
namespace {

std::int32_t initialSequenceSeed() {
    std::random_device rd;
    return static_cast<std::int32_t>(5000000u + (rd() % 2000000u));
}

} // namespace

struct SsoTransport::Impl : std::enable_shared_from_this<SsoTransport::Impl> {
    Impl(trantor::EventLoop* loop, SsoTransportConfig cfg)
        : loop(loop), config(std::move(cfg)), frames(config.guid), pending(loop),
          sequence(initialSequenceSeed()) {}

    trantor::EventLoop* loop;
    SsoTransportConfig config;
    // The same loop-owned identity is used for wire frames and signing.
    detail::SsoFrameCodec frames;
    // The pending table is drained before destroying the signer and link.
    detail::SsoPendingRequests pending;
    std::string qimei;

    std::unique_ptr<MsfClient> msf;
    std::unique_ptr<sign::QSignClient> qsign;

    enum class State { Idle, Connecting, Connected, Disconnected };
    State state{State::Idle};
    bool hasHeartbeatTimer{false};
    trantor::TimerId heartbeatTimer{0};
    bool hasHeartbeatAckTimer{false};
    trantor::TimerId heartbeatAckTimer{0};
    std::optional<std::int32_t> pendingHeartbeatSeq;
    bool hasConnectTimer{false};
    trantor::TimerId connectTimer{0};
    std::uint64_t connectEpoch{0};
    std::atomic<std::int32_t> sequence;
    std::atomic<SsoRequestId> nextRequestId{1};

    SsoConnectCallback connectCallback;
    SsoPushCallback pushCallback;
    SsoDisconnectCallback disconnectCallback;
    SsoChannelRequestsCallback channelRequestsCallback;

    sign::QSignClient* ensureQSign() {
        if (!qsign) {
            qsign = std::make_unique<sign::QSignClient>(loop, config.signApiKey);
        }
        return qsign.get();
    }

    std::int32_t nextSeq() {
        std::int32_t cur = sequence.fetch_add(1, std::memory_order_relaxed);
        if (cur >= 9900000 || cur < 1) {
            std::int32_t expected = cur + 1;
            sequence.compare_exchange_strong(expected, 5000000, std::memory_order_relaxed);
        }
        return cur > 0 ? cur : 5000000;
    }

    void stopHeartbeat() {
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

    void stopConnectTimer() {
        if (hasConnectTimer) {
            loop->invalidateTimer(connectTimer);
            hasConnectTimer = false;
        }
    }

    void startHeartbeat() {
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

    void sendHeartbeatAlive() {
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
        msf->send(frames.heartbeat(hbSeq));
    }

    void handleDisconnect(const std::string& reason) {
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
        if (qsign) {
            qsign->cancelAll();
        }
        if (wasConnecting && connectCallback) {
            auto cb = std::move(connectCallback);
            connectCallback = {};
            cb(reason);
        }
        pending.failAll(SsoError::Kind::Transport, reason, qsign);
        if (disconnectCallback) {
            disconnectCallback(reason);
        }
    }

    void shutdown() {
        state = State::Disconnected;
        stopConnectTimer();
        stopHeartbeat();
        connectCallback = {};
        pushCallback = {};
        disconnectCallback = {};
        channelRequestsCallback = {};
        pending.discard();
        if (qsign) {
            qsign->cancelAll();
            qsign.reset();
        }
        if (msf) {
            msf->stop();
            msf.reset();
        }
        frames.clearSecrets();
    }

    void handleFrame(std::vector<std::uint8_t> frame) {
        if (state != State::Connected) {
            return;
        }
        auto sso = frames.decode(frame);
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

    void transmit(const SsoRequestOptions& options, std::int32_t seq, const codec::SecInfo& secInfo) {
        if (state != State::Connected || !msf) {
            return;
        }
        if (options.encrypt == codec::EncryptType::D2Key && !frames.hasCredentials()) {
            pending.fail(seq, {SsoError::Kind::MissingCredentials, "sso: credentials cleared before transmit"});
            return;
        }
        auto outer = frames.encode(options, seq, secInfo, config.profile);
        if (outer.empty()) {
            pending.fail(seq, {SsoError::Kind::InvalidRequest, "sso: failed to build service frame"});
            return;
        }
        msf->send(std::move(outer));
    }

    void dispatchRequest(SsoRequestId id, SsoRequestOptions options, SsoResponseCallback callback) {
        if (options.command.empty()) {
            if (callback) {
                callback(std::unexpected(SsoError{SsoError::Kind::InvalidRequest,
                                                  "sso: empty command"}));
            }
            return;
        }
        if (state != State::Connected || !msf) {
            if (callback) {
                callback(std::unexpected(SsoError{SsoError::Kind::NotConnected,
                                                  "sso: MSF transport not connected"}));
            }
            return;
        }
        if (options.encrypt == codec::EncryptType::D2Key && !frames.hasCredentials()) {
            if (callback) {
                callback(std::unexpected(SsoError{SsoError::Kind::MissingCredentials,
                                                  "sso: credentials required for D2Key request"}));
            }
            return;
        }

        const std::int32_t seq = options.explicitSequence.value_or(nextSeq());
        const bool isOneWay = !callback;
        const bool needsSign = options.signIfWhitelisted &&
                               sign::isWhitelistedCommand(options.command) &&
                               !config.signUrl.empty();

        if (!isOneWay) {
            if (pending.contains(seq)) {
                callback(std::unexpected(SsoError{SsoError::Kind::InvalidRequest,
                                                  "sso: duplicate in-flight sequence"}));
                return;
            }
            const auto timeout = options.timeout.count() > 0
                                     ? options.timeout
                                     : config.defaultRequestTimeout;
            const std::weak_ptr<Impl> weak = shared_from_this();
            pending.add(id, seq, options.command, timeout, std::move(callback), [weak, seq] {
                if (auto self = weak.lock()) self->pending.expire(seq, self->qsign.get());
            });
        }

        if (!needsSign) {
            transmit(options, seq, {});
            return;
        }

        ensureQSign();
        const std::weak_ptr<Impl> weak = shared_from_this();
        auto signId = qsign->signWithTimeout(
            config.signUrl, options.command, seq, options.payload, config.signTimeout,
            [weak, seq, isOneWay, options](
                std::expected<sign::QSignResult, std::string> signedRes) {
                auto self = weak.lock();
                if (!self || self->state != State::Connected) return;
                if (!isOneWay) {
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
            }, frames.uin(), frames.machineId(), qimei);
        if (!isOneWay) pending.setSignId(seq, signId);
    }
};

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

void SsoTransport::setPushCallback(SsoPushCallback cb) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, cb = std::move(cb)]() mutable {
        impl->pushCallback = std::move(cb);
    });
}

void SsoTransport::setDisconnectCallback(SsoDisconnectCallback cb) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, cb = std::move(cb)]() mutable {
        impl->disconnectCallback = std::move(cb);
    });
}

void SsoTransport::setChannelRequestsCallback(SsoChannelRequestsCallback cb) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, cb = std::move(cb)]() mutable {
        impl->channelRequestsCallback = std::move(cb);
    });
}

void SsoTransport::connect(SsoConnectCallback onConnected) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, onConnected = std::move(onConnected)]() mutable {
        using State = Impl::State;
        if (impl->state == State::Connected) {
            if (onConnected) onConnected({});
            return;
        }
        if (impl->state == State::Connecting) {
            if (onConnected) onConnected("sso: connect already in progress");
            return;
        }
        impl->state = State::Connecting;
        const auto epoch = ++impl->connectEpoch;
        impl->connectCallback = std::move(onConnected);
        const auto timeout = impl->config.defaultRequestTimeout.count() > 0
                                 ? impl->config.defaultRequestTimeout
                                 : std::chrono::seconds{15};
        const std::weak_ptr<Impl> timeoutWeak = impl;
        impl->hasConnectTimer = true;
        impl->connectTimer = impl->loop->runAfter(
            static_cast<double>(timeout.count()) / 1000.0, [timeoutWeak, epoch] {
                if (auto self = timeoutWeak.lock(); self && self->state == State::Connecting &&
                    self->connectEpoch == epoch) {
                    self->handleDisconnect("msf: connection timeout");
                }
            });
        if (!impl->qsign) {
            impl->qsign = std::make_unique<sign::QSignClient>(impl->loop, impl->config.signApiKey);
        }
        impl->msf = std::make_unique<MsfClient>(impl->loop);
        const std::weak_ptr<Impl> weak = impl;
        impl->msf->setFrameCallback([weak](std::vector<std::uint8_t> frame) {
            if (auto self = weak.lock()) {
                self->handleFrame(std::move(frame));
            }
        });
        impl->msf->setErrorCallback([weak](std::string err) {
            if (auto self = weak.lock()) {
                self->handleDisconnect(err);
            }
        });
        impl->msf->start(impl->config.msf, [weak](std::string error) {
            using State = Impl::State;
            auto self = weak.lock();
            if (!self) return;
            if (!error.empty()) {
                self->handleDisconnect(error);
                return;
            }
            if (self->state != State::Connecting) return;
            self->stopConnectTimer();
            self->state = State::Connected;
            self->startHeartbeat();
            if (self->connectCallback) {
                auto cb = std::move(self->connectCallback);
                self->connectCallback = {};
                cb({});
            }
        });
    });
}

void SsoTransport::disconnect() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] {
        impl->handleDisconnect("sso: disconnected");
    });
}

void SsoTransport::setCredentials(std::uint64_t uin, std::string uid,
                                  std::span<const std::uint8_t> a2,
                                  std::span<const std::uint8_t> d2,
                                  std::span<const std::uint8_t, 16> d2Key) {
    std::vector<std::uint8_t> a2Copy(a2.begin(), a2.end());
    std::vector<std::uint8_t> d2Copy(d2.begin(), d2.end());
    std::array<std::uint8_t, 16> d2KeyCopy{};
    std::copy(d2Key.begin(), d2Key.end(), d2KeyCopy.begin());

    auto impl = impl_;
    impl->loop->runInLoop([impl, uin, uid = std::move(uid),
                           a2Copy = std::move(a2Copy),
                           d2Copy = std::move(d2Copy),
                           d2KeyCopy]() mutable {
        impl->frames.setCredentials(uin, std::move(uid), std::move(a2Copy), std::move(d2Copy), d2KeyCopy);
        OPENSSL_cleanse(d2KeyCopy.data(), d2KeyCopy.size());
    });
}

void SsoTransport::setIdentity(std::uint64_t uin, std::string uid) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, uin, uid = std::move(uid)]() mutable {
        impl->frames.setIdentity(uin, std::move(uid));
    });
}

void SsoTransport::setDeviceGuid(std::array<std::uint8_t, 16> guid) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, guid] {
        impl->config.guid = guid;
        impl->frames.setDeviceGuid(guid);
    });
}

void SsoTransport::setQimei(std::string qimei) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, qimei = std::move(qimei)]() mutable {
        impl->qimei = std::move(qimei);
    });
}

void SsoTransport::clearCredentials() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] {
        impl->frames.clearCredentials();
    });
}

void SsoTransport::updateSecurityChannelSession(std::string uinOverride,
                                                std::chrono::milliseconds wait,
                                                sign::SecurityChannelCallback callback) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, uinOverride = std::move(uinOverride), wait,
                           callback = std::move(callback)]() mutable {
        if (impl->config.signUrl.empty()) {
            if (callback) callback(sign::SecurityChannelBatch{false, {}});
            return;
        }
        const std::string effectiveUin = uinOverride.empty() ? impl->frames.uin() : uinOverride;
        (void)impl->ensureQSign()->updateChannelSession(
            impl->config.signUrl, effectiveUin, impl->frames.machineId(), impl->qimei,
            impl->config.signTimeout, std::move(callback), wait);
    });
}

void SsoTransport::completeSecurityChannelRequest(std::uint64_t requestId,
                                                  bool ok,
                                                  std::string cmdOrError,
                                                  std::span<const std::uint8_t> responsePayload,
                                                  sign::SecurityChannelCallback callback) {
    std::vector<std::uint8_t> copy(responsePayload.begin(), responsePayload.end());
    auto impl = impl_;
    impl->loop->runInLoop([impl, requestId, ok, cmdOrError = std::move(cmdOrError),
                           copy = std::move(copy), callback = std::move(callback)]() mutable {
        if (impl->config.signUrl.empty()) {
            if (callback) callback(sign::SecurityChannelBatch{false, {}});
            return;
        }
        (void)impl->ensureQSign()->completeChannelRequest(
            impl->config.signUrl, impl->frames.machineId(), requestId, ok, cmdOrError, copy,
            impl->config.signTimeout, std::move(callback));
    });
}

void SsoTransport::pollSecurityChannelRequests(std::chrono::milliseconds wait,
                                               sign::SecurityChannelCallback callback) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, wait, callback = std::move(callback)]() mutable {
        if (impl->config.signUrl.empty()) {
            if (callback) callback(sign::SecurityChannelBatch{false, {}});
            return;
        }
        (void)impl->ensureQSign()->pollChannelRequests(
            impl->config.signUrl, impl->frames.machineId(), wait, impl->config.signTimeout,
            std::move(callback));
    });
}

void SsoTransport::closeSecurityChannelSession() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] {
        if (impl->qsign && !impl->config.signUrl.empty()) {
            impl->qsign->closeChannelSession(impl->config.signUrl, impl->frames.machineId());
        }
    });
}

SsoRequestId SsoTransport::sendRequest(SsoRequestOptions options, SsoResponseCallback callback) {
    auto impl = impl_;
    const SsoRequestId id = impl->nextRequestId.fetch_add(1, std::memory_order_relaxed);
    impl->loop->runInLoop([impl, id, options = std::move(options),
                           callback = std::move(callback)]() mutable {
        impl->dispatchRequest(id, std::move(options), std::move(callback));
    });
    return id;
}

void SsoTransport::sendOneWay(SsoRequestOptions options) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, options = std::move(options)]() mutable {
        impl->dispatchRequest(0, std::move(options), {});
    });
}


void SsoTransport::cancelRequest(SsoRequestId id) {
    if (id == 0) return;
    auto impl = impl_;
    impl->loop->runInLoop([impl, id] {
        impl->pending.cancel(id, impl->qsign.get());
    });
}

std::int32_t SsoTransport::allocateSequence() {
    return impl_->nextSeq();
}

} // namespace deepsuki::qqnt::msf
