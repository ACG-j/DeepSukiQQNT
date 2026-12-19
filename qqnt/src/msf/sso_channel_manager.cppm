module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <trantor/net/EventLoop.h>
export module deepsuki.qqnt.msf.sso_channel_manager;
import std;
import deepsuki.qqnt.msf.sso_frame_codec;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.sign.qsign_client;

export namespace deepsuki::qqnt::msf::detail {

// Owns the optional signer and all security-channel calls. The transport keeps
// pending-request ordering separate and only borrows the live signer pointer
// while it is draining those requests.
class SsoChannelManager {
public:
    SsoChannelManager(trantor::EventLoop* loop, std::string signUrl,
                      std::string apiKey, std::chrono::milliseconds timeout,
                      const SsoFrameCodec& frames);
    ~SsoChannelManager();
    SsoChannelManager(const SsoChannelManager&) = delete;
    SsoChannelManager& operator=(const SsoChannelManager&) = delete;

    bool enabled() const noexcept { return !signUrl_.empty(); }
    void ensure();
    sign::QSignClient* signer() noexcept;
    void cancelAll();
    void shutdown();

    void setQimei(std::string qimei);
    sign::SignRequestId sign(const SsoRequestOptions& options, std::int32_t sequence,
                             sign::QSignCallback callback);

    void updateSecurityChannelSession(std::string uinOverride,
                                      std::chrono::milliseconds wait,
                                      sign::SecurityChannelCallback callback);
    void completeSecurityChannelRequest(std::uint64_t requestId, bool ok,
                                        std::string cmdOrError,
                                        std::span<const std::uint8_t> responsePayload,
                                        sign::SecurityChannelCallback callback);
    void pollSecurityChannelRequests(std::chrono::milliseconds wait,
                                     sign::SecurityChannelCallback callback);
    void closeSecurityChannelSession();

private:
    trantor::EventLoop* loop_;
    std::string signUrl_;
    std::string apiKey_;
    std::chrono::milliseconds timeout_;
    const SsoFrameCodec& frames_;
    std::string qimei_;
    std::unique_ptr<sign::QSignClient> qsign_;
};

} // namespace deepsuki::qqnt::msf::detail


namespace deepsuki::qqnt::msf::detail {

SsoChannelManager::SsoChannelManager(trantor::EventLoop* loop, std::string signUrl,
                                     std::string apiKey,
                                     std::chrono::milliseconds timeout,
                                     const SsoFrameCodec& frames)
    : loop_(loop), signUrl_(std::move(signUrl)), apiKey_(std::move(apiKey)),
      timeout_(timeout), frames_(frames) {}

SsoChannelManager::~SsoChannelManager() = default;

void SsoChannelManager::ensure() {
    if (!qsign_) {
        qsign_ = std::make_unique<sign::QSignClient>(loop_, apiKey_);
    }
}

sign::QSignClient* SsoChannelManager::signer() noexcept {
    return qsign_.get();
}

void SsoChannelManager::cancelAll() {
    if (qsign_) qsign_->cancelAll();
}

void SsoChannelManager::shutdown() {
    cancelAll();
    qsign_.reset();
}

void SsoChannelManager::setQimei(std::string qimei) {
    qimei_ = std::move(qimei);
}

sign::SignRequestId SsoChannelManager::sign(const SsoRequestOptions& options,
                                            std::int32_t sequence,
                                            sign::QSignCallback callback) {
    ensure();
    return qsign_->signWithTimeout(signUrl_, options.command, sequence, options.payload,
                                   timeout_, std::move(callback), frames_.uin(),
                                   frames_.machineId(), qimei_);
}

void SsoChannelManager::updateSecurityChannelSession(
    std::string uinOverride, std::chrono::milliseconds wait,
    sign::SecurityChannelCallback callback) {
    if (!enabled()) {
        if (callback) callback(sign::SecurityChannelBatch{false, {}});
        return;
    }
    ensure();
    const std::string effectiveUin = uinOverride.empty() ? frames_.uin() : uinOverride;
    (void)qsign_->updateChannelSession(signUrl_, effectiveUin, frames_.machineId(), qimei_,
                                       timeout_, std::move(callback), wait);
}

void SsoChannelManager::completeSecurityChannelRequest(
    std::uint64_t requestId, bool ok, std::string cmdOrError,
    std::span<const std::uint8_t> responsePayload,
    sign::SecurityChannelCallback callback) {
    if (!enabled()) {
        if (callback) callback(sign::SecurityChannelBatch{false, {}});
        return;
    }
    ensure();
    (void)qsign_->completeChannelRequest(signUrl_, frames_.machineId(), requestId, ok,
                                         cmdOrError, responsePayload, timeout_,
                                         std::move(callback));
}

void SsoChannelManager::pollSecurityChannelRequests(
    std::chrono::milliseconds wait, sign::SecurityChannelCallback callback) {
    if (!enabled()) {
        if (callback) callback(sign::SecurityChannelBatch{false, {}});
        return;
    }
    ensure();
    (void)qsign_->pollChannelRequests(signUrl_, frames_.machineId(), wait, timeout_,
                                      std::move(callback));
}

void SsoChannelManager::closeSecurityChannelSession() {
    if (qsign_ && enabled()) {
        qsign_->closeChannelSession(signUrl_, frames_.machineId());
    }
}

} // namespace deepsuki::qqnt::msf::detail
