module;
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.session.qr_login_state;

export namespace deepsuki::qqnt::runtime {

struct BotClientCallbacks {
    // Note: qrUrl and pngImage may contain sensitive QR credentials; never log them.
    std::function<void(std::vector<std::uint8_t> pngImage, std::string qrUrl)> onQrCode;
    std::function<void(session::QrLoginState state)> onStateChanged;
    std::function<void(bool success, int retcode, std::string message)> onLoginResult;
    std::function<void()> onOnline;
    std::function<void(std::string reason, std::string title, std::string message)> onOffline;
    std::function<void(unsigned attempt, std::chrono::milliseconds delay, std::string reason)> onReconnect;

    std::function<void(const protocol::BotMessage& message, std::int64_t messageId)> onMessage;
    std::function<void(const protocol::PushEvent& notice)> onNotice;
    std::function<void(const protocol::PushEvent& request)> onRequest;
    std::function<void(codec::SsoResponse packet)> onOtherPushPacket;
    std::function<void(std::string level, std::string message)> onDiagnostic;
};

}  // namespace deepsuki::qqnt::runtime
