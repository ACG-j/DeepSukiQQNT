module;
#include <trantor/net/EventLoop.h>

module deepsuki.qqnt.msf.sso_pending_requests;
import std;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.sign.qsign_client;
import deepsuki.qqnt.codec.sso;

namespace deepsuki::qqnt::msf::detail {

bool SsoPendingRequests::contains(std::int32_t seq) const {
    return bySeq_.contains(seq);
}

void SsoPendingRequests::add(SsoRequestId id, std::int32_t seq, std::string command,
                              std::chrono::milliseconds timeout, SsoResponseCallback callback,
                              std::function<void()> onTimeout) {
    PendingRequest entry;
    entry.id = id;
    entry.command = std::move(command);
    entry.callback = std::move(callback);
    if (timeout.count() > 0) {
        const double seconds = static_cast<double>(timeout.count()) / 1000.0;
        entry.hasTimer = true;
        entry.timerId = loop_->runAfter(seconds, std::move(onTimeout));
    }
    byId_[id] = seq;
    bySeq_.emplace(seq, std::move(entry));
}

bool SsoPendingRequests::setSignId(std::int32_t seq, sign::SignRequestId signId) {
    auto it = bySeq_.find(seq);
    if (it == bySeq_.end()) return false;
    it->second.signId = signId;
    return true;
}

void SsoPendingRequests::stopTimer(PendingRequest& request) {
    if (request.hasTimer) loop_->invalidateTimer(request.timerId);
}

void SsoPendingRequests::cancelSign(const PendingRequest& request, sign::QSignClient* signer) {
    if (request.signId != 0 && signer) signer->cancel(request.signId);
}

std::optional<SsoPendingRequests::PendingRequest> SsoPendingRequests::take(std::int32_t seq, bool expired) {
    auto it = bySeq_.find(seq);
    if (it == bySeq_.end()) return std::nullopt;
    PendingRequest request = std::move(it->second);
    byId_.erase(request.id);
    bySeq_.erase(it);
    if (!expired) stopTimer(request);
    return request;
}

bool SsoPendingRequests::complete(codec::SsoResponse& response) {
    auto request = take(response.sequence);
    if (!request) return false;
    if (request->callback) request->callback(std::move(response));
    return true;
}

void SsoPendingRequests::fail(std::int32_t seq, SsoError error) {
    auto request = take(seq);
    if (request && request->callback) request->callback(std::unexpected(std::move(error)));
}

void SsoPendingRequests::expire(std::int32_t seq, sign::QSignClient* signer) {
    auto request = take(seq, true);
    if (!request) return;
    cancelSign(*request, signer);
    if (request->callback) {
        request->callback(std::unexpected(SsoError{SsoError::Kind::Timeout,
            "sso: request timed out (" + request->command + ")"}));
    }
}

void SsoPendingRequests::cancel(SsoRequestId id, sign::QSignClient* signer) {
    auto it = byId_.find(id);
    if (it == byId_.end()) return;
    const auto seq = it->second;
    auto request = take(seq);
    if (!request) return;
    cancelSign(*request, signer);
    if (request->callback) {
        request->callback(std::unexpected(SsoError{SsoError::Kind::Cancelled, "sso: cancelled"}));
    }
}

void SsoPendingRequests::failAll(SsoError::Kind kind, const std::string& reason,
                                  const std::unique_ptr<sign::QSignClient>& signer) {
    auto items = std::move(bySeq_);
    bySeq_.clear();
    byId_.clear();
    for (auto& [seq, request] : items) {
        stopTimer(request);
        cancelSign(request, signer.get());
        if (request.callback) request.callback(std::unexpected(SsoError{kind, reason}));
    }
}

void SsoPendingRequests::discard() {
    for (auto& [seq, request] : bySeq_) {
        stopTimer(request);
        request.callback = {};
    }
    bySeq_.clear();
    byId_.clear();
}

} // namespace deepsuki::qqnt::msf::detail
