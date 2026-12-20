module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>

export module deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.platform.profile;
export import deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.session.session_identity;

export namespace deepsuki::qqnt::session {

// Async QQNT production session managing QR generation, polling, confirmation,
// command-9 ticket exchange, SsoInfoSync registration, SSO heartbeat, and logout.
// The caller's EventLoop must remain running until BotSession is destroyed.
class BotSession {
public:
    explicit BotSession(trantor::EventLoop* loop, BotSessionConfig config);
    ~BotSession();
    BotSession(const BotSession&) = delete;
    BotSession& operator=(const BotSession&) = delete;

    void setCallbacks(BotSessionCallbacks callbacks);
    void setDeviceIdentity(DeviceIdentity device);

    // Starts an asynchronous QR login + registration session.
    void startQrLogin();

    // Connects and registers using existing A2/D2/D2Key tickets.
    // Remains in Authenticated until SsoInfoSync confirms "register success".
    void startWithCredentials(std::uint64_t uin, std::string uid,
                              std::span<const std::uint8_t> a2,
                              std::span<const std::uint8_t> d2,
                              std::span<const std::uint8_t, 16> d2Key);

    // Retries SsoInfoSync registration when currently in Authenticated state.
    void retryRegistration();

    // Cancels an active login attempt and cleanses ephemeral login material.
    void cancel();

    // Sends UnRegister (when Online), clears credentials, and disconnects transport.
    // `after` runs on the session loop once the in-memory session is idle.
    void logout(std::function<void()> after = {});

    msf::SsoRequestId sendSsoRequest(msf::SsoRequestOptions options,
                                     msf::SsoResponseCallback callback);
    void sendSsoOneWay(msf::SsoRequestOptions options);
    void cancelSsoRequest(msf::SsoRequestId id);

    // Builds and sends HttpConn.0x6ff_501 using the internal A2 ticket without exposing A2.
    void sendHighwaySessionRequest(msf::SsoResponseCallback callback);

    // Uploads one file through Highway. A2 is copied into frames inside the session
    // and is not returned to the caller.
    using HighwayUploadRequest = ::deepsuki::qqnt::session::HighwayUploadRequest;
    void uploadHighway(
        HighwayUploadRequest request,
        std::function<void(std::expected<void, std::string>)> callback);

    [[nodiscard]] trantor::EventLoop* eventLoop() const noexcept;
    [[nodiscard]] net::HttpProxy httpProxy() const;

    // Writes the current A2/D2/D2Key, UIN, UID, and device GUID to a JSON
    // keystore. Ticket bytes are not logged. The callback runs on the EventLoop.
    void saveKeystore(
        std::string path,
        std::function<void(std::expected<void, std::string>)> callback);

    [[nodiscard]] QrLoginState state() const noexcept;
    [[nodiscard]] bool isAuthenticated() const noexcept;
    [[nodiscard]] bool isOnline() const noexcept;
    [[nodiscard]] bool isReconnecting() const noexcept;
    [[nodiscard]] std::uint64_t uin() const noexcept;
    [[nodiscard]] std::string uid() const;
    [[nodiscard]] std::optional<AccountProfile> accountProfile() const;
    // Updates the in-memory profile. It is not written to the keystore.
    void setAccountProfile(AccountProfile profile);
    [[nodiscard]] const platform::ClientProfile& clientProfile() const noexcept;

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

} // namespace deepsuki::qqnt::session
