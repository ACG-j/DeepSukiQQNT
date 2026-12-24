module;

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
import mcpplibs.mwrap.openssl;
import mcpplibs.mwrap.trantor;

using namespace mcpplibs::mwrap::openssl::macros;

#include "sso_transport_impl.hpp"

namespace deepsuki::qqnt::msf {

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
                           a2Copy = std::move(a2Copy), d2Copy = std::move(d2Copy),
                           d2KeyCopy]() mutable {
        impl->credentials.setCredentials(uin, std::move(uid), std::move(a2Copy),
                                         std::move(d2Copy), d2KeyCopy);
        OPENSSL_cleanse(d2KeyCopy.data(), d2KeyCopy.size());
    });
}

void SsoTransport::setIdentity(std::uint64_t uin, std::string uid) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, uin, uid = std::move(uid)]() mutable {
        impl->credentials.setIdentity(uin, std::move(uid));
    });
}

void SsoTransport::setDeviceGuid(std::array<std::uint8_t, 16> guid) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, guid] {
        impl->config.guid = guid;
        impl->credentials.setDeviceGuid(guid);
    });
}

void SsoTransport::setQimei(std::string qimei) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, qimei = std::move(qimei)]() mutable {
        impl->channels.setQimei(std::move(qimei));
    });
}

void SsoTransport::clearCredentials() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] {
        impl->credentials.clearCredentials();
    });
}

} // namespace deepsuki::qqnt::msf
