#pragma once

#include "deepsuki/qqnt/msf/sso_transport.hpp"

#include <trantor/net/EventLoop.h>
#include <unordered_map>

namespace deepsuki::qqnt::msf::detail {

// Loop-confined owner of request/sequence correlation and deadline timers.
// Its caller supplies a weak-owner deadline handler and the live signer for
// cancellation. Entries are detached before any cancellation/user callback.
class SsoPendingRequests {
public:
    explicit SsoPendingRequests(trantor::EventLoop* loop) : loop_(loop) {}
    bool contains(std::int32_t seq) const;
    void add(SsoRequestId id, std::int32_t seq, std::string command,
             std::chrono::milliseconds timeout, SsoResponseCallback callback,
             std::function<void()> onTimeout);
    bool setSignId(std::int32_t seq, sign::SignRequestId signId);
    bool complete(codec::SsoResponse& response);
    void fail(std::int32_t seq, SsoError error);
    void expire(std::int32_t seq, sign::QSignClient* signer);
    void cancel(SsoRequestId id, sign::QSignClient* signer);
    // A callback may shut down or reconnect the owner, replacing the signer.
    void failAll(SsoError::Kind kind, const std::string& reason,
                 const std::unique_ptr<sign::QSignClient>& signer);
    void discard(); // Silent shutdown; caller separately shuts down the signer.

private:
    struct PendingRequest {
        SsoRequestId id{0};
        std::string command;
        bool hasTimer{false};
        trantor::TimerId timerId{0};
        sign::SignRequestId signId{0};
        SsoResponseCallback callback;
    };
    std::optional<PendingRequest> take(std::int32_t seq, bool expired = false);
    void stopTimer(PendingRequest& request);
    static void cancelSign(const PendingRequest& request, sign::QSignClient* signer);

    trantor::EventLoop* loop_;
    std::unordered_map<std::int32_t, PendingRequest> bySeq_;
    std::unordered_map<SsoRequestId, std::int32_t> byId_;
};

} // namespace deepsuki::qqnt::msf::detail
