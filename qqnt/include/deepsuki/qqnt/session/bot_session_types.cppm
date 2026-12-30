module;
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

export module deepsuki.qqnt.session.bot_session_types;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
export import deepsuki.qqnt.session.qr_login_state;

export namespace deepsuki::qqnt::session {

struct BotSessionConfig {
    msf::SsoTransportConfig transport;
    std::chrono::seconds qrLifetime{std::chrono::seconds{120}};
    std::chrono::seconds qrPollInterval{std::chrono::seconds{2}};
    std::chrono::seconds ssoHeartbeatInterval{std::chrono::seconds{270}};
    bool autoReconnect{true};
    std::chrono::milliseconds reconnectInitialDelay{std::chrono::seconds{1}};
    std::chrono::milliseconds reconnectMaxDelay{std::chrono::seconds{60}};
    std::string deviceName{"DeepSuki-QQNT"};
};

struct BotSessionCallbacks {
    // Note: qrUrl and pngImage may contain sensitive QR credentials; never log them.
    std::function<void(std::vector<std::uint8_t> pngImage, std::string qrUrl)> onQrCode;
    std::function<void(QrLoginState state)> onStateChanged;
    std::function<void(bool success, int retcode, std::string message)> onLoginResult;
    std::function<void()> onOnline;
    std::function<void(std::string reason, std::string title, std::string message)> onOffline;
    // Fired when a dropped session will be retried with the saved tickets.
    std::function<void(unsigned attempt, std::chrono::milliseconds delay, std::string reason)> onReconnect;
    std::function<void(codec::SsoResponse packet)> onPushPacket;
    // Diagnostic messages contain only fixed labels and numeric counters.
    std::function<void(std::string level, std::string message)> onDiagnostic;
};

struct HighwayUploadRequest {
    std::string url;
    std::uint32_t commandId{0};
    std::vector<std::uint8_t> serviceTicket;
    std::vector<std::uint8_t> extendInfo;
    std::vector<std::uint8_t> file;
    std::filesystem::path filePath;
    std::uint64_t fileSize{0};
    std::array<std::uint8_t, 16> fileMd5{};
    std::uint32_t chunkSize{1024U * 1024U};
};

} // namespace deepsuki::qqnt::session
