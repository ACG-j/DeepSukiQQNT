#pragma once

#include <trantor/net/EventLoop.h>

namespace deepsuki::qqnt::msf {

struct SsoTransport::Impl : std::enable_shared_from_this<SsoTransport::Impl> {
    Impl(trantor::EventLoop* loop, SsoTransportConfig cfg);

    trantor::EventLoop* loop;
    SsoTransportConfig config;
    detail::SsoCredentials credentials;
    detail::SsoPendingRequests pending;
    detail::SsoChannelManager channels;
    detail::SsoRequestPreparer requestPreparer;
    std::unique_ptr<MsfClient> msf;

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

    std::int32_t nextSeq();
    void stopHeartbeat();
    void stopConnectTimer();
    void startHeartbeat();
    void sendHeartbeatAlive();
    void handleDisconnect(const std::string& reason);
    void shutdown();
    void handleFrame(std::vector<std::uint8_t> frame);
    void transmit(const SsoRequestOptions& options, std::int32_t seq,
                  const codec::SecInfo& secInfo);
    void dispatchRequest(SsoRequestId id, SsoRequestOptions options,
                         SsoResponseCallback callback);
};

} // namespace deepsuki::qqnt::msf
