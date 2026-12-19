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

export module deepsuki.qqnt.sign.qsign_client;
export import deepsuki.qqnt.sign.qsign_types;

export namespace deepsuki::qqnt::sign {

// Signing provider HTTP contract:
//   POST {"cmd","seq","src":hex,"uin":optional decimal string,
//         "machine_id":optional device GUID in hex, "qimei":optional string}
//     -> {"value":{"sign","token","extra"}, "channel_requests"?:[...]}
// Optional local security-channel extension (404/405 yields supported=false):
//   POST /channel/session, /channel/complete, /channel/poll, /channel/close
// Public methods may be called off-loop; callbacks run on the event loop.
// The running loop must outlive this object, including its destructor, which
// waits for queued shutdown work when called off-loop.
class QSignClient {
public:
    explicit QSignClient(trantor::EventLoop* loop);
    QSignClient(trantor::EventLoop* loop, std::string apiKey);
    ~QSignClient();
    QSignClient(const QSignClient&) = delete;
    QSignClient& operator=(const QSignClient&) = delete;

    void sign(const std::string& url, const std::string& cmd, std::int32_t seq,
              std::span<const std::uint8_t> src, QSignCallback callback);

    // Submits a signing request with an explicit per-request timeout and returns
    // a handle that can be cancelled via cancel(). Returns 0 if rejected eagerly.
    SignRequestId signWithTimeout(const std::string& url, const std::string& cmd,
                                  std::int32_t seq, std::span<const std::uint8_t> src,
                                  std::chrono::milliseconds timeout, QSignCallback callback,
                                  std::string uin = {}, std::string machineId = {},
                                  std::string qimei = {});

    SignRequestId updateChannelSession(
        const std::string& signUrl, const std::string& uin,
        const std::string& machineId, const std::string& qimei,
        std::chrono::milliseconds timeout, SecurityChannelCallback callback,
        std::chrono::milliseconds wait = std::chrono::milliseconds{25});

    SignRequestId completeChannelRequest(
        const std::string& signUrl, const std::string& machineId,
        std::uint64_t requestId, bool ok, const std::string& cmdOrError,
        std::span<const std::uint8_t> responsePayload,
        std::chrono::milliseconds timeout, SecurityChannelCallback callback);

    SignRequestId pollChannelRequests(
        const std::string& signUrl, const std::string& machineId,
        std::chrono::milliseconds wait, std::chrono::milliseconds timeout,
        SecurityChannelCallback callback);

    void closeChannelSession(
        const std::string& signUrl, const std::string& machineId,
        std::chrono::milliseconds timeout = std::chrono::milliseconds{3000});

    void cancel(SignRequestId id);
    void cancelAll();

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

} // namespace deepsuki::qqnt::sign
