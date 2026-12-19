module;
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.msf.sso_transport;
import std;
import deepsuki.qqnt.msf.msf_client;
import deepsuki.qqnt.msf.sso_channel_manager;
import deepsuki.qqnt.msf.sso_credentials;
import deepsuki.qqnt.msf.sso_frame_codec;
import deepsuki.qqnt.msf.sso_pending_requests;
import deepsuki.qqnt.msf.sso_request_preparer;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.codec.service_frame;
#include "sso_transport_impl.hpp"

namespace deepsuki::qqnt::msf {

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
        impl->channels.ensure();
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

} // namespace deepsuki::qqnt::msf
