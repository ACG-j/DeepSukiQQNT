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

void SsoTransport::updateSecurityChannelSession(
    std::string uinOverride, std::chrono::milliseconds wait,
    sign::SecurityChannelCallback callback) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, uinOverride = std::move(uinOverride), wait,
                           callback = std::move(callback)]() mutable {
        impl->channels.updateSecurityChannelSession(std::move(uinOverride), wait,
                                                    std::move(callback));
    });
}

void SsoTransport::completeSecurityChannelRequest(
    std::uint64_t requestId, bool ok, std::string cmdOrError,
    std::span<const std::uint8_t> responsePayload,
    sign::SecurityChannelCallback callback) {
    std::vector<std::uint8_t> copy(responsePayload.begin(), responsePayload.end());
    auto impl = impl_;
    impl->loop->runInLoop([impl, requestId, ok, cmdOrError = std::move(cmdOrError),
                           copy = std::move(copy), callback = std::move(callback)]() mutable {
        impl->channels.completeSecurityChannelRequest(
            requestId, ok, std::move(cmdOrError), copy, std::move(callback));
    });
}

void SsoTransport::pollSecurityChannelRequests(
    std::chrono::milliseconds wait, sign::SecurityChannelCallback callback) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, wait, callback = std::move(callback)]() mutable {
        impl->channels.pollSecurityChannelRequests(wait, std::move(callback));
    });
}

void SsoTransport::closeSecurityChannelSession() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] {
        impl->channels.closeSecurityChannelSession();
    });
}

} // namespace deepsuki::qqnt::msf
