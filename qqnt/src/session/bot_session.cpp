module;

module deepsuki.qqnt.session.bot_session;
import std;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.session.session_identity;
import deepsuki.qqnt.session.session_channel;
import deepsuki.qqnt.session.session_connection;
import deepsuki.qqnt.session.session_epoch;
import deepsuki.qqnt.session.session_heartbeat;
import deepsuki.qqnt.session.session_lifecycle;
import deepsuki.qqnt.session.session_qr_login;
import deepsuki.qqnt.session.session_registration;
import deepsuki.qqnt.session.session_requests;
import deepsuki.qqnt.session.session_state;
import deepsuki.qqnt.session.session_transport;

import mcpplibs.mwrap.openssl;
import mcpplibs.mwrap.trantor;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::session {

// Components borrow only the collaborators they use. The shared assembly is
// retained by queued API operations, or transiently by epoch-checked callbacks.
// Each timer and protocol operation has one owner; destruction runs on the loop.
struct BotSession::Impl {
    trantor::EventLoop* loop;
    BotSessionConfig config;
    BotSessionCallbacks callbacks;
    detail::SessionEpoch epoch;
    detail::SessionState state;
    detail::SessionTransport transport;
    detail::LoginRequestSlot loginRequest;
    detail::SessionConnection connection;
    detail::SessionChannel channel;
    detail::SessionHeartbeat heartbeat;
    detail::SessionRegistration registration;
    detail::SessionQrLogin qr;
    detail::SessionLifecycle lifecycle;
    detail::SessionRequests requests;

    Impl(trantor::EventLoop* loop, BotSessionConfig cfg)
        : loop(loop), config(std::move(cfg)), state(callbacks), loginRequest(transport),
          connection(loop, config, callbacks, epoch, state, transport),
          channel(loop, config, callbacks, epoch, state, transport),
          heartbeat(loop, config, callbacks, epoch, state, transport, channel),
          registration(config, callbacks, epoch, state, transport, loginRequest, connection, channel, heartbeat),
          qr(loop, config, callbacks, epoch, state, transport, loginRequest, channel, registration),
          lifecycle(loop, config, callbacks, epoch, state, transport, loginRequest, connection,
                    channel, heartbeat, registration, qr),
          requests(loop, config, state, transport) {
        if (std::ranges::all_of(config.transport.guid, [](std::uint8_t b) { return b == 0; })) {
            if (auto dev = DeviceIdentity::generateRandom(config.deviceName)) {
                state.setDeviceIdentity(*dev);
                config.transport.guid = dev->guid;
            }
        } else {
            DeviceIdentity dev;
            dev.guid = config.transport.guid;
            dev.deviceName = config.deviceName;
            state.setDeviceIdentity(std::move(dev));
        }
        config.transport.profile.deviceName = config.deviceName;
    }
};

BotSession::BotSession(trantor::EventLoop* loop, BotSessionConfig config)
    : impl_(std::make_shared<Impl>(loop, std::move(config))) {
    impl_->epoch.bind(impl_);
    impl_->lifecycle.attach();
}

BotSession::~BotSession() {
    auto impl = std::move(impl_);
    if (impl->loop->isInLoopThread()) {
        impl->lifecycle.shutdown();
        return;
    }
    std::promise<void> finished;
    auto done = finished.get_future();
    impl->loop->runInLoop([impl, &finished] {
        impl->lifecycle.shutdown();
        finished.set_value();
    });
    done.wait();
}

void BotSession::setCallbacks(BotSessionCallbacks callbacks) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, callbacks = std::move(callbacks)]() mutable {
        impl->callbacks = std::move(callbacks);
    });
}

void BotSession::setDeviceIdentity(DeviceIdentity device) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, device = std::move(device)]() mutable {
        impl->config.transport.guid = device.guid;
        impl->config.transport.profile.deviceName = device.deviceName;
        if (impl->transport) impl->transport->setDeviceGuid(impl->config.transport.guid);
        impl->state.setDeviceIdentity(std::move(device));
    });
}

void BotSession::startQrLogin() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] { impl->lifecycle.startQrLogin(); });
}

void BotSession::startWithCredentials(std::uint64_t uin, std::string uid,
                                      std::span<const std::uint8_t> a2,
                                      std::span<const std::uint8_t> d2,
                                      std::span<const std::uint8_t, 16> d2Key) {
    std::vector<std::uint8_t> a2Copy(a2.begin(), a2.end());
    std::vector<std::uint8_t> d2Copy(d2.begin(), d2.end());
    std::array<std::uint8_t, 16> keyCopy{};
    std::copy(d2Key.begin(), d2Key.end(), keyCopy.begin());

    auto impl = impl_;
    impl->loop->runInLoop([impl, uin, uid = std::move(uid),
                           a2Copy = std::move(a2Copy),
                           d2Copy = std::move(d2Copy),
                           keyCopy]() mutable {
        impl->lifecycle.startWithCredentials(uin, std::move(uid), a2Copy, d2Copy, keyCopy);
        if (!a2Copy.empty()) OPENSSL_cleanse(a2Copy.data(), a2Copy.size());
        if (!d2Copy.empty()) OPENSSL_cleanse(d2Copy.data(), d2Copy.size());
        OPENSSL_cleanse(keyCopy.data(), keyCopy.size());
    });
}

void BotSession::retryRegistration() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] { impl->registration.registerSession(impl->epoch.current()); });
}

void BotSession::cancel() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] { impl->lifecycle.cancel(); });
}

void BotSession::logout(std::function<void()> after) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, after = std::move(after)]() mutable { impl->lifecycle.logout(std::move(after)); });
}

msf::SsoRequestId BotSession::sendSsoRequest(msf::SsoRequestOptions options,
                                             msf::SsoResponseCallback callback) {
    auto impl = impl_;
    return impl->requests.send(std::move(options), std::move(callback));
}

void BotSession::sendSsoOneWay(msf::SsoRequestOptions options) {
    auto impl = impl_;
    impl->requests.sendOneWay(std::move(options));
}

void BotSession::cancelSsoRequest(msf::SsoRequestId id) {
    if (id == 0) return;
    auto impl = impl_;
    impl->requests.cancel(id);
}

void BotSession::sendHighwaySessionRequest(msf::SsoResponseCallback callback) {
    auto impl = impl_;
    auto run = [impl, callback = std::move(callback)]() mutable {
        impl->requests.sendHighwaySessionRequest(std::move(callback));
    };
    if (impl->loop->isInLoopThread()) run();
    else impl->loop->runInLoop(std::move(run));
}

QrLoginState BotSession::state() const noexcept { return impl_->state.publishedState(); }

bool BotSession::isAuthenticated() const noexcept {
    const auto s = state();
    return s == QrLoginState::Authenticated || s == QrLoginState::Online;
}

bool BotSession::isOnline() const noexcept { return state() == QrLoginState::Online; }

bool BotSession::isReconnecting() const noexcept { return impl_->connection.isReconnecting(); }

std::uint64_t BotSession::uin() const noexcept { return impl_->state.uin(); }

std::string BotSession::uid() const { return impl_->state.uid(); }

std::optional<AccountProfile> BotSession::accountProfile() const { return impl_->state.accountProfile(); }

void BotSession::setAccountProfile(AccountProfile profile) {
    auto impl = impl_;
    auto apply = [impl, profile = std::move(profile)]() mutable {
        impl->state.setAccountProfile(std::move(profile));
    };
    if (impl->loop->isInLoopThread()) apply();
    else impl->loop->runInLoop(std::move(apply));
}

const platform::ClientProfile& BotSession::clientProfile() const noexcept { return impl_->config.transport.profile; }

trantor::EventLoop* BotSession::eventLoop() const noexcept { return impl_->loop; }

net::HttpProxy BotSession::httpProxy() const {
    return {impl_->config.transport.msf.proxyHost, impl_->config.transport.msf.proxyPort};
}

void BotSession::saveKeystore(std::string path, std::function<void(std::expected<void, std::string>)> callback) {
    auto impl = impl_;
    auto run = [impl, path = std::move(path), callback = std::move(callback)]() mutable {
        auto result = impl->state.saveKeystore(path);
        if (callback) callback(std::move(result));
    };
    if (impl->loop->isInLoopThread()) run();
    else impl->loop->runInLoop(std::move(run));
}

void BotSession::uploadHighway(HighwayUploadRequest request,
                              std::function<void(std::expected<void, std::string>)> callback) {
    auto impl = impl_;
    auto run = [impl, request = std::move(request), callback = std::move(callback)]() mutable {
        impl->requests.uploadHighway(std::move(request), std::move(callback));
    };
    if (impl->loop->isInLoopThread()) run();
    else impl->loop->runInLoop(std::move(run));
}

} // namespace deepsuki::qqnt::session
