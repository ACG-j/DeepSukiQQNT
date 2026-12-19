module;
#include <atomic>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.sign.qsign_client;
import std;
import deepsuki.qqnt.sign.qsign_http;
import deepsuki.qqnt.sign.qsign_protocol;

namespace deepsuki::qqnt::sign {
using detail::adaptChannelResponse;
using detail::adaptSignResponse;
using detail::closeBody;
using detail::completeBody;
using detail::deriveChannelUrl;
using detail::pollBody;
using detail::sessionBody;
using detail::signBody;

struct QSignClient::Impl {
    Impl(trantor::EventLoop* loop, std::string apiKey)
        : http(std::make_shared<detail::HttpTransport>(loop, std::move(apiKey))) {}
    std::shared_ptr<detail::HttpTransport> http;
};

QSignClient::QSignClient(trantor::EventLoop* loop) : QSignClient(loop, {}) {}

QSignClient::QSignClient(trantor::EventLoop* loop, std::string apiKey)
    : impl_(std::make_shared<Impl>(loop, std::move(apiKey))) {}

QSignClient::~QSignClient() {
    auto impl = std::move(impl_->http);
    if (impl->loop->isInLoopThread()) {
        impl->shutdown();
        return;
    }
    std::promise<void> finished;
    auto done = finished.get_future();
    impl->loop->runInLoop([impl, &finished] {
        impl->shutdown();
        // TcpClient shutdown can itself queue connector work. Drain that
        // turn before the owner is allowed to stop the event loop.
        impl->loop->queueInLoop([impl, &finished] { finished.set_value(); });
    });
    done.wait();
}

void QSignClient::sign(const std::string& url, const std::string& cmd, std::int32_t seq,
                       std::span<const std::uint8_t> src, QSignCallback callback) {
    (void)signWithTimeout(url, cmd, seq, src, std::chrono::milliseconds{0}, std::move(callback));
}

SignRequestId QSignClient::signWithTimeout(const std::string& url, const std::string& cmd,
                                           std::int32_t seq, std::span<const std::uint8_t> src,
                                           std::chrono::milliseconds timeout,
                                           QSignCallback callback, std::string uin,
                                           std::string machineId, std::string qimei) {
    if (src.size() > 2 * 1024 * 1024) {
        impl_->http->loop->runInLoop([callback = std::move(callback)]() mutable {
            if (callback) callback(std::unexpected("qsign: src too large"));
        });
        return 0;
    }
    auto body = signBody(cmd, seq, src, uin, machineId, qimei);
    return impl_->http->enqueuePost(url, std::move(body), timeout,
                              adaptSignResponse(std::move(callback)));
}

SignRequestId QSignClient::updateChannelSession(
    const std::string& signUrl, const std::string& uin,
    const std::string& machineId, const std::string& qimei,
    std::chrono::milliseconds timeout, SecurityChannelCallback callback,
    std::chrono::milliseconds wait) {
    auto url = deriveChannelUrl(signUrl, "session");
    if (!url) {
        impl_->http->loop->runInLoop([callback = std::move(callback)]() mutable {
            if (callback) callback(std::unexpected("qsign: invalid sign URL"));
        });
        return 0;
    }
    auto body = sessionBody(uin, machineId, qimei, wait);
    return impl_->http->enqueuePost(std::move(*url), std::move(body), timeout,
                              adaptChannelResponse(std::move(callback)));
}

SignRequestId QSignClient::completeChannelRequest(
    const std::string& signUrl, const std::string& machineId,
    std::uint64_t requestId, bool ok, const std::string& cmdOrError,
    std::span<const std::uint8_t> responsePayload,
    std::chrono::milliseconds timeout, SecurityChannelCallback callback) {
    auto url = deriveChannelUrl(signUrl, "complete");
    if (!url) {
        impl_->http->loop->runInLoop([callback = std::move(callback)]() mutable {
            if (callback) callback(std::unexpected("qsign: invalid sign URL"));
        });
        return 0;
    }
    auto body = completeBody(machineId, requestId, ok, cmdOrError, responsePayload);
    return impl_->http->enqueuePost(std::move(*url), std::move(body), timeout,
                              adaptChannelResponse(std::move(callback)));
}

SignRequestId QSignClient::pollChannelRequests(
    const std::string& signUrl, const std::string& machineId,
    std::chrono::milliseconds wait, std::chrono::milliseconds timeout,
    SecurityChannelCallback callback) {
    auto url = deriveChannelUrl(signUrl, "poll");
    if (!url) {
        impl_->http->loop->runInLoop([callback = std::move(callback)]() mutable {
            if (callback) callback(std::unexpected("qsign: invalid sign URL"));
        });
        return 0;
    }
    auto body = pollBody(machineId, wait);
    return impl_->http->enqueuePost(std::move(*url), std::move(body), timeout,
                              adaptChannelResponse(std::move(callback)));
}

void QSignClient::closeChannelSession(
    const std::string& signUrl, const std::string& machineId,
    std::chrono::milliseconds timeout) {
    auto url = deriveChannelUrl(signUrl, "close");
    if (!url) return;
    (void)impl_->http->enqueuePost(std::move(*url), closeBody(machineId), timeout, {});
}

void QSignClient::cancel(SignRequestId id) {
    if (id == 0) return;
    auto impl = impl_->http;
    impl->loop->runInLoop([impl, id] { impl->cancelById(id); });
}

void QSignClient::cancelAll() {
    auto impl = impl_->http;
    impl->loop->runInLoop([impl] { impl->cancelAll(); });
}

} // namespace deepsuki::qqnt::sign
