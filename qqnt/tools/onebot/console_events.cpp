#include <algorithm>
#include <atomic>
#include <chrono>
#include <optional>
#include <utility>
#include <variant>

#include "options.hpp"
#include "console_events.hpp"
#include "qr_output.hpp"
#include "process_stop.hpp"

import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.logging.event_log;
import deepsuki.qqnt.util.qr_code;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.session.qr_login_state;

namespace deepsuki::qqnt::cli::onebot {

namespace {

std::string sanitizeForLog(std::string_view input, std::size_t maxLen = 120) {
    std::string out;
    out.reserve(std::min(input.size(), maxLen));
    for (const unsigned char ch : input) {
        if (out.size() >= maxLen) {
            out.append("...");
            break;
        }
        if (ch == '\r' || ch == '\n' || ch == '\t') {
            out.push_back(' ');
        } else if (ch < 0x20 || ch == 0x7F) {
            continue;
        } else {
            out.push_back(static_cast<char>(ch));
        }
    }
    return out;
}

std::string sanitizeKickText(std::string text, std::size_t maxLen) {
    constexpr std::string_view hidden = "[链接已隐藏]";
    for (std::size_t scheme = text.find("://"); scheme != std::string::npos;) {
        auto begin = scheme;
        while (begin > 0) {
            const char ch = text[begin - 1];
            if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                  (ch >= '0' && ch <= '9') || ch == '+' || ch == '-' || ch == '.')) break;
            --begin;
        }
        const auto end = text.find_first_of(" \r\n\t<>\"'", scheme + 3);
        text.replace(begin, end == std::string::npos ? end : end - begin, hidden);
        scheme = text.find("://", begin + hidden.size());
    }
    if (text.size() > maxLen) {
        auto end = maxLen;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) --end;
        text.resize(end);
        text.append("...");
    }
    return sanitizeForLog(text, text.size());
}

} // namespace

runtime::BotClientCallbacks makeConsoleCallbacks(
    const ServerCliOptions& opt, bool consoleTty, bool managed,
    const std::shared_ptr<session::BotSession>& botSession,
    const std::shared_ptr<runtime::BotClient>& botClient,
    const std::shared_ptr<logging::EventLog>& managementLog,
    LoginProgress& progress) {
    auto& refreshCount = progress.refreshCount;
    auto& fastLogin = progress.fastLogin;
    util::TerminalQrStyle qrStyle = util::TerminalQrStyle::ColorHalfBlock;
    if (opt.qrAscii) {
        qrStyle = util::TerminalQrStyle::AsciiCompat;
    } else if (opt.qrNoColor || (!consoleTty && !opt.qrColorExplicit)) {
        qrStyle = util::TerminalQrStyle::PlainHalfBlock;
    }

    runtime::BotClientCallbacks cbs;
    cbs.onQrCode = [&opt, qrStyle](std::vector<std::uint8_t> pngImage, std::string qrUrl) {
        if (stopRequested()) {
            return;
        }
        // Security: never print or log qrUrl or QR signature strings.
        auto qr = util::QrCode::encodeText(qrUrl);
        if (qr.has_value()) {
            logging::console().writeRaw("\n" + qr->renderTerminal(qrStyle, 2));
        } else {
            logging::console().warn("qr", "could not render terminal matrix (" + qr.error() + ")");
        }
        writeQrImageFile(opt.qrFile, pngImage, qr ? std::optional<util::QrCode>(*qr) : std::nullopt);
        logging::console().info("qr",
            std::string("Scan the QR code above with QQ Mobile.") +
            (opt.keepQr ? "" : " (Image file is removed after login.)"));
    };

    cbs.onStateChanged = [&opt, managementLog](session::QrLoginState state) {
        if (stopRequested()) {
            return;
        }
        switch (state) {
            case session::QrLoginState::WaitingForScan:
                logging::console().record(managementLog.get(), logging::Level::Info, "qr",
                    "Waiting for scan...", "等待扫码");
                break;
            case session::QrLoginState::WaitingForConfirmation:
                logging::console().record(managementLog.get(), logging::Level::Event, "qr",
                    "QR scanned! Please confirm login in QQ Mobile...", "等待手机确认");
                break;
            case session::QrLoginState::Confirmed:
                logging::console().event("qr", "Confirmed, exchanging login tickets...");
                break;
            case session::QrLoginState::Authenticated:
                logging::console().record(managementLog.get(), logging::Level::Info, "session",
                    "Tickets verified, registering online status...", "登录凭据已验证，正在注册");
                break;
            case session::QrLoginState::Expired:
                removeQrFileIfNeeded(opt.qrFile, opt.keepQr);
                logging::console().record(managementLog.get(), logging::Level::Warn, "qr",
                    "QR code expired.", "二维码已过期");
                break;
            case session::QrLoginState::Cancelled:
                removeQrFileIfNeeded(opt.qrFile, opt.keepQr);
                break;
            case session::QrLoginState::Failed:
                removeQrFileIfNeeded(opt.qrFile, opt.keepQr);
                logging::console().record(managementLog.get(), logging::Level::Error, "login",
                    "", "登录失败");
                break;
            default:
                break;
        }
    };

    cbs.onLoginResult = [&opt, &botSession, &refreshCount, &fastLogin, managementLog, managed](
                            bool success, int retcode, std::string message) {
        if (success) {
            return;
        }
        managementLog->append("error", "登录尝试失败，错误码：" + std::to_string(retcode));
        if (botSession->isReconnecting()) {
            logging::console().warn("session",
                "reconnect attempt failed (" + sanitizeForLog(message, 160) + "). Retrying.");
            return;
        }
        if (fastLogin.exchange(false)) {
            logging::console().warn("session",
                "fast login failed (" + sanitizeForLog(message, 160) + "). Showing a QR code.");
            // A rejected registration can leave the session Authenticated.
            // Clear it before starting QR login, and never hold the logger mutex
            // across callbacks which may synchronously report state changes.
            botSession->logout([botSession] { botSession->startQrLogin(); });
            return;
        }
        removeQrFileIfNeeded(opt.qrFile, opt.keepQr);
        logging::console().error("login",
            "Failed (code=" + std::to_string(retcode) + "): " + message);
        if (stopRequested()) {
            return;
        }
        const bool isExpired = (botSession->state() == session::QrLoginState::Expired ||
                                message == "QR code expired");
        if (isExpired && opt.autoRefresh && refreshCount.load() < opt.maxRefresh) {
            const int attemptNum = refreshCount.fetch_add(1) + 1;
            logging::console().info("qr",
                "Refreshing QR code (attempt " + std::to_string(attemptNum) +
                "/" + std::to_string(opt.maxRefresh) + ")...");
            botSession->startQrLogin();
            return;
        }
        if (!managed) requestStop(1);
    };

    cbs.onOnline = [&opt, &botSession, &botClient, &refreshCount, &fastLogin, managementLog]() {
        if (stopRequested()) {
            return;
        }
        fastLogin.store(false);
        removeQrFileIfNeeded(opt.qrFile, opt.keepQr);
        refreshCount.store(0);
        const std::uint64_t uin = botSession->uin();
        const auto profile = botSession->accountProfile();
        const std::string nickname = (profile && !profile->nickname.empty())
            ? sanitizeForLog(profile->nickname, 64)
            : "-";
        logging::console().record(managementLog.get(), logging::Level::Success, "session",
            "Online! UIN=" + std::to_string(uin) + " Nickname=" + nickname,
            "QQ 会话已上线");
        logging::console().info("onebot",
            "Active endpoints: " + std::to_string(opt.endpoints.size()));

        botSession->saveKeystore(opt.keystorePath, [path = opt.keystorePath](auto saved) {
            if (saved.has_value()) {
                logging::console().success("session", "login tickets saved to " + path);
            } else {
                logging::console().warn("session", "could not save login tickets: " + saved.error());
            }
        });

        botClient->fetchFriends(false, [](auto res) {
            if (res.has_value()) {
                logging::console().success("sync", "Loaded " + std::to_string(res->size()) + " friends.");
            } else {
                logging::console().warn("sync", "Friend list preload failed: " + res.error());
            }
        });
        botClient->fetchGroups(false, [](auto res) {
            if (res.has_value()) {
                logging::console().success("sync", "Loaded " + std::to_string(res->size()) + " groups.");
            } else {
                logging::console().warn("sync", "Group list preload failed: " + res.error());
            }
        });
    };

    cbs.onOffline = [managementLog, &opt, managed](std::string reason, std::string title, std::string message) {
        const char* offlineSummary = reason == "kicked" ? "QQ 会话被服务器踢下线" :
                                     reason == "disconnected" ? "QQ 连接已断开" :
                                     reason == "logout" ? "QQ 已退出登录" : "QQ 会话已离线";
        if (reason == "disconnected" && message.find("heartbeat timeout") != std::string::npos)
            offlineSummary = "QQ 连接已断开：网络心跳超时";
        else if (reason == "disconnected" && message.find("heartbeat rejected") != std::string::npos)
            offlineSummary = "QQ 连接已断开：网络心跳被拒绝";
        const bool kicked = reason == "kicked";
        const std::string detail = kicked
            ? sanitizeKickText(std::move(title), 96) + " - " + sanitizeKickText(std::move(message), 512)
            : sanitizeForLog(title, 64) + " - " + sanitizeForLog(message, 128);
        removeQrFileIfNeeded(opt.qrFile, opt.keepQr);
        logging::console().record(
            managementLog.get(),
            kicked ? logging::Level::Error : logging::Level::Warn,
            "session",
            "Offline (" + reason + "): " + detail,
            kicked ? std::string(offlineSummary) + "：" + detail : std::string(offlineSummary));
        if (kicked && !managed) {
            requestStop(1);
        }
    };

    cbs.onReconnect = [managementLog](unsigned attempt, std::chrono::milliseconds delay, std::string reason) {
        const auto seconds = std::max<long long>(1, (delay.count() + 999) / 1000);
        logging::console().record(managementLog.get(), logging::Level::Warn, "session",
            "reconnecting in " + std::to_string(seconds) + "s (attempt " + std::to_string(attempt) +
            "): " + sanitizeForLog(reason, 128),
            "准备重新连接，第 " + std::to_string(attempt) + " 次，等待 " + std::to_string(seconds) + " 秒");
    };

    cbs.onDiagnostic = [managementLog](std::string level, std::string message) {
        managementLog->append(level, message, "security");
    };

    cbs.onMessage = [](const protocol::BotMessage& msg, int64_t messageId) {
        const std::string text = sanitizeForLog(onebot11::segmentsToCqString(msg.segments), 100);
        const std::string name = sanitizeForLog(
            !msg.senderName.empty() ? msg.senderName : msg.senderCard, 32);
        logging::console().message(
            messageId, msg.chatType == protocol::ChatType::Group,
            msg.peerUin, msg.senderUin, name, text);
    };

    cbs.onNotice = [](const protocol::PushEvent& notice) {
        if (const auto* gr = std::get_if<protocol::GroupRecallNotice>(&notice)) {
            logging::console().event("notice",
                "group_recall group=" + std::to_string(gr->groupUin) +
                " author=" + std::to_string(gr->authorUin) + " seq=" + std::to_string(gr->sequence));
        } else if (const auto* fr = std::get_if<protocol::FriendRecallNotice>(&notice)) {
            logging::console().event("notice",
                "friend_recall user=" + std::to_string(fr->fromUin) +
                " seq=" + std::to_string(fr->sequence));
        } else if (const auto* nudge = std::get_if<protocol::GroupNudgeNotice>(&notice)) {
            logging::console().event("notice",
                "group_poke group=" + std::to_string(nudge->groupUin) +
                " operator=" + std::to_string(nudge->operatorUin) +
                " target=" + std::to_string(nudge->targetUin));
        } else if (const auto* mc = std::get_if<protocol::GroupMemberChangeNotice>(&notice)) {
            logging::console().event("notice",
                std::string("group_member_") + (mc->isIncrease ? "increase" : "decrease") +
                " group=" + std::to_string(mc->groupUin) + " user=" + std::to_string(mc->memberUin));
        }
    };

    cbs.onRequest = [](const protocol::PushEvent& req) {
        if (const auto* fr = std::get_if<protocol::FriendRequestNotice>(&req)) {
            logging::console().warn("request",
                "friend user=" + std::to_string(fr->sourceUin) +
                " comment=\"" + sanitizeForLog(fr->message, 64) + "\"");
        } else if (const auto* jr = std::get_if<protocol::GroupJoinRequestNotice>(&req)) {
            logging::console().warn("request",
                "group_add group=" + std::to_string(jr->groupUin) +
                " user=" + std::to_string(jr->targetUin) +
                " comment=\"" + sanitizeForLog(jr->comment, 64) + "\"");
        } else if (const auto* inv = std::get_if<protocol::GroupInviteNotice>(&req)) {
            logging::console().warn("request",
                "group_invite group=" + std::to_string(inv->groupUin) +
                " user=" + std::to_string(inv->targetUin));
        }
    };

    return cbs;
}

} // namespace deepsuki::qqnt::cli::onebot
