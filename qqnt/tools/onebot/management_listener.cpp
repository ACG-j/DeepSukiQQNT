#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "options.hpp"
#include "management_listener.hpp"


import deepsuki.qqnt.management.config;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.logging.event_log;

import deepsuki.qqnt;

namespace deepsuki::qqnt::cli::onebot {

std::expected<std::shared_ptr<onebot11::OneBot11Server>, int> createManagementListener(
    trantor::EventLoop* loop, const ServerCliOptions& opt,
    const std::shared_ptr<session::BotSession>& botSession,
    const std::shared_ptr<runtime::BotClient>& botClient,
    const std::shared_ptr<logging::EventLog>& managementLog) {
    // A separate HTTP-only listener is enabled only with an independent management token.
    std::shared_ptr<onebot11::OneBot11Server> managementServer;
    std::string managementToken = opt.mgmtToken;
    if (managementToken.empty()) {
        if (const char* token = std::getenv("DEEPSUKI_QQNT_MANAGEMENT_TOKEN"); token && *token) {
            managementToken = token;
        }
    }
    if (!managementToken.empty()) {
        if (managementToken.size() < 16 || managementToken.size() > 512 ||
            std::any_of(managementToken.begin(), managementToken.end(), [](unsigned char c) { return c < 0x21 || c > 0x7e; })) {
            logging::console().error("management", "Invalid management token");
            return std::unexpected(2);
        }
        onebot11::OneBot11Config cfg;
        cfg.managementOnly = true;
        cfg.accessToken = managementToken;
        cfg.enableHttp = true;
        cfg.enableWs = false;
        cfg.enableHeartbeats = false;
        cfg.httpPort = opt.mgmtPort != 0 ? opt.mgmtPort : 6098;
        if (!opt.mgmtHost.empty()) {
            cfg.host = opt.mgmtHost;
        } else if (const char* host = std::getenv("DEEPSUKI_QQNT_MANAGEMENT_HOST"); host && *host) {
            cfg.host = host;
        }
        if (opt.mgmtPort == 0) {
            if (const char* port = std::getenv("DEEPSUKI_QQNT_MANAGEMENT_PORT"); port && *port) {
                try {
                    const auto parsed = std::stoul(port);
                    if (parsed == 0 || parsed > 65535) throw std::out_of_range("port");
                    cfg.httpPort = static_cast<std::uint16_t>(parsed);
                } catch (...) {
                    logging::console().error("management", "Invalid management port");
                    return std::unexpected(2);
                }
            }
        }
        cfg.managementHandler = [botSession, botClient, managementLog, configPath = opt.configPath, qrFile = opt.qrFile,
                                 sukiForcedOff = opt.sukiCommandForcedOff,
                                 signUrl = opt.signUrl, signUrlFromCli = opt.signUrlFromCli,
                                 keystorePath = opt.keystorePath](
            const std::string& action, const nlohmann::json& params) -> std::expected<nlohmann::json, std::string> {
            using Json = nlohmann::json;
            using session::QrLoginState;
            const auto state = botSession->state();
            if (action == "management/capabilities")
                return Json{{"api_version", "1"}, {"app_version", std::string(kFrameworkVersion)},
                            {"capabilities", {"status", "config", "login", "qr", "logs", "logout"}}};
            if (action == "management/status") {
                const char* label = "unknown";
                switch (state) {
                    case QrLoginState::Idle: label = "idle"; break;
                    case QrLoginState::WaitingForScan: label = "waiting_for_scan"; break;
                    case QrLoginState::WaitingForConfirmation: label = "waiting_for_confirmation"; break;
                    case QrLoginState::Confirmed: label = "confirmed"; break;
                    case QrLoginState::Authenticated: label = "authenticated"; break;
                    case QrLoginState::Online: label = "online"; break;
                    case QrLoginState::Expired: label = "expired"; break;
                    case QrLoginState::Cancelled: label = "cancelled"; break;
                    case QrLoginState::Failed: label = "failed"; break;
                }
                const auto [safeSignUrl, hidden] = management::redactSignUrlForDisplay(signUrl);
                return Json{{"state", label}, {"online", botSession->isOnline()},
                            {"reconnecting", botSession->isReconnecting()},
                            {"sign_url", safeSignUrl}, {"sign_url_hidden", hidden},
                            {"sign_url_from_cli", signUrlFromCli}};
            }
            if (action == "management/config") return management::readConfig(configPath);
            if (action == "management/suki") {
                auto result = management::readSukiSetting(configPath);
                if (!result) return std::unexpected(result.error());
                (*result)["active"] = botClient->sukiCommandEnabled();
                (*result)["forced_off"] = sukiForcedOff;
                return result;
            }
            if (action == "management/suki/save") {
                if (sukiForcedOff && params.is_object() && params.contains("enabled") &&
                    params["enabled"].is_boolean() && params["enabled"].get<bool>())
                    return std::unexpected("suki command disabled by startup option");
                auto result = management::saveSukiSetting(configPath, params);
                if (!result) return std::unexpected(result.error());
                botClient->setSukiCommandEnabled((*result)["enabled"].get<bool>());
                (*result)["active"] = botClient->sukiCommandEnabled();
                (*result)["forced_off"] = sukiForcedOff;
                return result;
            }
            if (action == "management/logs") {
                return managementLog->snapshot();
            }
            if (action == "management/validate") return management::updateEndpoints(configPath, params, false);
            if (action == "management/save") return management::updateEndpoints(configPath, params, true);
            if (action == "management/login/start") {
                if (state == QrLoginState::Idle || state == QrLoginState::Expired ||
                    state == QrLoginState::Cancelled || state == QrLoginState::Failed) {
                    botSession->startQrLogin();
                    return Json{{"started", true}};
                }
                return std::unexpected("login is already active or account is online");
            }
            if (action == "management/qr") {
                if (state != QrLoginState::WaitingForScan && state != QrLoginState::WaitingForConfirmation)
                    return std::unexpected("QR code is not available");
                std::ifstream in(qrFile, std::ios::binary);
                if (!in) return std::unexpected("QR code is not available");
                std::vector<uint8_t> image((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                if (image.empty() || image.size() > 2 * 1024 * 1024)
                    return std::unexpected("QR code is invalid");
                return Json{{"png_base64", net::base64Encode(image)}};
            }
            if (action == "management/logout") {
                if (params.contains("start_login") && !params["start_login"].is_boolean())
                    return std::unexpected("start_login must be a boolean");
                std::error_code ignored;
                if (!keystorePath.empty()) std::filesystem::remove(keystorePath, ignored);
                managementLog->append("info", "已退出登录");
                if (params.value("start_login", true)) botSession->logout([botSession] { botSession->startQrLogin(); });
                else botSession->logout();
                return Json{{"ok", true}};
            }
            return std::unexpected("unknown management action");
        };
        managementServer = std::make_shared<onebot11::OneBot11Server>(loop, botClient, std::move(cfg));
    }
    return managementServer;
}

} // namespace deepsuki::qqnt::cli::onebot
