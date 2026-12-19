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

SsoRequestId SsoTransport::sendRequest(SsoRequestOptions options,
                                       SsoResponseCallback callback) {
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
        impl->pending.cancel(id, impl->channels.signer());
    });
}

std::int32_t SsoTransport::allocateSequence() {
    return impl_->nextSeq();
}

} // namespace deepsuki::qqnt::msf
