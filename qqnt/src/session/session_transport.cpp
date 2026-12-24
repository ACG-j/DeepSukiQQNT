module;

module deepsuki.qqnt.session.session_transport;
import std;
import deepsuki.qqnt.msf.sso_transport;
import deepsuki.qqnt.session.session_store;

import mcpplibs.mwrap.trantor;
import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::session::detail {

bool SessionTransport::ensure(trantor::EventLoop* loop, const msf::SsoTransportConfig& config) {
    std::lock_guard lock(mutex_);
    if (transport_) return false;
    transport_ = std::make_shared<msf::SsoTransport>(loop, config);
    return true;
}

std::shared_ptr<msf::SsoTransport> SessionTransport::share() const {
    std::lock_guard lock(mutex_);
    return transport_;
}

void SessionTransport::installCredentials(const SessionStore& store) {
    const auto& creds = store.credentials();
    std::array<std::uint8_t, 16> d2Key{};
    std::copy_n(creds.d2Key().data(), d2Key.size(), d2Key.begin());
    transport_->setCredentials(store.uin(), store.uid(), creds.a2(), creds.d2(), d2Key);
    OPENSSL_cleanse(d2Key.data(), d2Key.size());
}

void SessionTransport::shutdown() {
    std::shared_ptr<msf::SsoTransport> old;
    {
        std::lock_guard lock(mutex_);
        old = std::move(transport_);
    }
    if (old) old->disconnect();
}

void LoginRequestSlot::send(msf::SsoRequestOptions options, msf::SsoResponseCallback complete) {
    id_ = transport_->sendRequest(std::move(options), std::move(complete));
}

void LoginRequestSlot::cancel() {
    if (id_ != 0 && transport_) {
        const auto id = id_;
        forget();
        transport_->cancelRequest(id);
    }
}

} // namespace deepsuki::qqnt::session::detail
