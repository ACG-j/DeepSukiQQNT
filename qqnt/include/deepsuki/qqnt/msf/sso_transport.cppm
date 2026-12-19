module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include <array>

export module deepsuki.qqnt.msf.sso_transport;
export import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.sign.qsign_types;

export namespace deepsuki::qqnt::msf {

// Async SSO request multiplexer and server-push dispatcher over MsfClient and QSignClient.
// All public methods are safe to call from off-loop threads; callbacks run on the EventLoop.
// The running EventLoop must outlive this object, including its destructor.
class SsoTransport {
public:
    explicit SsoTransport(trantor::EventLoop* loop, SsoTransportConfig config);
    ~SsoTransport();
    SsoTransport(const SsoTransport&) = delete;
    SsoTransport& operator=(const SsoTransport&) = delete;

    void setPushCallback(SsoPushCallback cb);
    void setDisconnectCallback(SsoDisconnectCallback cb);
    void setChannelRequestsCallback(SsoChannelRequestsCallback cb);

    void connect(SsoConnectCallback onConnected);
    void disconnect();

    void setCredentials(std::uint64_t uin, std::string uid,
                        std::span<const std::uint8_t> a2,
                        std::span<const std::uint8_t> d2,
                        std::span<const std::uint8_t, 16> d2Key);
    void setIdentity(std::uint64_t uin, std::string uid);
    void setDeviceGuid(std::array<std::uint8_t, 16> guid);
    void setQimei(std::string qimei);
    void clearCredentials();

    void updateSecurityChannelSession(std::string uinOverride,
                                      std::chrono::milliseconds wait,
                                      sign::SecurityChannelCallback callback);
    void completeSecurityChannelRequest(std::uint64_t requestId,
                                        bool ok,
                                        std::string cmdOrError,
                                        std::span<const std::uint8_t> responsePayload,
                                        sign::SecurityChannelCallback callback);
    void pollSecurityChannelRequests(std::chrono::milliseconds wait,
                                     sign::SecurityChannelCallback callback);
    void closeSecurityChannelSession();

    SsoRequestId sendRequest(SsoRequestOptions options, SsoResponseCallback callback);
    void sendOneWay(SsoRequestOptions options);
    void cancelRequest(SsoRequestId id);

    [[nodiscard]] std::int32_t allocateSequence();

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

} // namespace deepsuki::qqnt::msf
