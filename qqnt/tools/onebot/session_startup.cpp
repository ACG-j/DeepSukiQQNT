#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>

#include "options.hpp"
#include "session_startup.hpp"
#include "option_values.hpp"
#include "process_stop.hpp"

import deepsuki.qqnt.logging.console_logger;

namespace deepsuki::qqnt::cli::onebot {

namespace {

platform::ClientProfile buildClientProfile(std::string_view platformName) {
    if (platformName == "linux-latest") return platform::ClientProfile::linuxLatest();
    if (platformName == "windows-latest") return platform::ClientProfile::windowsLatest();
    if (platformName == "linux") return platform::ClientProfile::linux();
    if (platformName == "macos") return platform::ClientProfile::macos();
    return platform::ClientProfile::windows();
}

} // namespace

PreparedSession prepareSession(ServerCliOptions& opt) {
    PreparedSession prepared;
    auto& sessionCfg = prepared.config;
    sessionCfg.transport.msf.host = opt.msfHost;
    sessionCfg.transport.msf.port = opt.msfPort;
    sessionCfg.transport.msf.proxyHost = opt.proxyHost;
    sessionCfg.transport.msf.proxyPort = opt.proxyPort;
    sessionCfg.transport.signUrl = opt.signUrl;
    sessionCfg.transport.signApiKey = opt.signApiKey;
    sessionCfg.transport.profile = buildClientProfile(opt.platformName);
    sessionCfg.deviceName = opt.deviceName;
    sessionCfg.transport.profile.deviceName = opt.deviceName;
    sessionCfg.qrLifetime = std::chrono::seconds{std::max(15, opt.qrLifetimeSeconds)};
    sessionCfg.qrPollInterval = std::chrono::seconds{std::max(1, opt.pollIntervalSeconds)};
    sessionCfg.ssoHeartbeatInterval = std::chrono::seconds{std::max(0, opt.ssoHeartbeatSeconds)};

    if (opt.keystorePath.empty()) {
        if (!opt.configPath.empty()) {
            const auto parent = std::filesystem::path(opt.configPath).parent_path();
            opt.keystorePath = (parent.empty() ? std::filesystem::path("keystore.json")
                                               : parent / "keystore.json")
                                   .string();
        } else {
            opt.keystorePath = "keystore.json";
        }
    }

    auto& restored = prepared.restored;
    if (opt.autoLogin && std::filesystem::exists(opt.keystorePath)) {
        auto loaded = session::loadKeystoreFile(opt.keystorePath);
        if (!loaded.has_value()) {
            logging::console().warn("session",
                "keystore could not be read (" + loaded.error() + "). QR login will be used.");
        } else {
            const auto savedGuid = toHex(loaded->guid);
            if (!opt.guidHex.empty() && opt.guidHex != savedGuid) {
                logging::console().warn("session",
                    "config GUID differs from the keystore; using the saved device id.");
            }
            opt.guidHex = savedGuid;
            if (!loaded->deviceName.empty()) {
                opt.deviceName = loaded->deviceName;
                sessionCfg.deviceName = loaded->deviceName;
                sessionCfg.transport.profile.deviceName = loaded->deviceName;
            }
            logging::console().info("session",
                "keystore found for UIN=" + std::to_string(loaded->uin) + ". Trying fast login.");
            restored = std::move(*loaded);
        }
    }

    if (!opt.guidHex.empty()) {
        if (auto guid = parseGuidHex(opt.guidHex)) {
            sessionCfg.transport.guid = *guid;
        }
    }

    logging::console().banner(
        "============================================================",
        "  DeepSuki QQNT OneBot 11 Server",
        "提示：本软件是免费软件，如果你是收费获得的，那么你就被骗了",
        "开源地址：https://github.com/xiaojiang233/DeepSukiQQNT");
    logging::console().info("init",
        "platform=" + opt.platformName + " version=" + sessionCfg.transport.profile.version +
        " device=" + opt.deviceName);
    logging::console().info("init",
        "msf=" + opt.msfHost + ":" + std::to_string(opt.msfPort) +
        (opt.proxyHost.empty() ? " (direct)" : (" via proxy " + opt.proxyHost + ":" + std::to_string(opt.proxyPort))));
    logging::console().info("init",
        "qsign=" + (opt.signUrl.empty() ? std::string("<disabled>") : opt.signUrl));
    logging::console().info("init",
        std::string("suki=") + (opt.sukiCommand ? "on" : "off"));
    logging::console().info("init",
        std::string("flash_save=") + (opt.autoSaveFlash ? ("on (" + (opt.flashSaveDir.empty() ? std::string("flash_images") : opt.flashSaveDir) + ")") : "off"));

    return prepared;
}

void startLogin(session::BotSession& botSession, const ServerCliOptions& opt,
                std::optional<session::KeystoreSnapshot>& restored, std::atomic<bool>& fastLogin) {
    if (!stopRequested() && restored.has_value() && restored->canFastLogin()) {
        fastLogin.store(true);
        botSession.startWithCredentials(
            restored->uin, restored->uid, restored->a2, restored->d2, restored->d2Key);
        restored.reset();
    } else if (!stopRequested() && !opt.deferLogin) {
        botSession.startQrLogin();
    }
}

} // namespace deepsuki::qqnt::cli::onebot
