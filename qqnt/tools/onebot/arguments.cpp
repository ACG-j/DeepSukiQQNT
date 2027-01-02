#include "arguments.hpp"
#include "config_commands.hpp"
#include "config_file.hpp"
#include "config_store.hpp"
#include "control_commands.hpp"
#include "device_commands.hpp"
#include "endpoint_commands.hpp"
#include "options.hpp"
#include "option_values.hpp"
#include "run_server.hpp"

#include <cstdlib>
#include <iostream>

#include "deepsuki/qqnt/version.hpp"

import deepsuki.qqnt.cli.onebot_tree;
import deepsuki.qqnt.logging.console_logger;
import mcpplibs.cmdline;

namespace deepsuki::qqnt::cli::onebot {

namespace {

using mcpplibs::cmdline::ParsedArgs;

constexpr const char* kEndpointFlags[] = {
    "host", "http-port", "ws-port", "share-port", "no-http", "no-ws", "token",
    "post-format", "reverse-ws", "webhook", "webhook-secret", "heartbeat-ms", "no-heartbeat",
};

bool populateServerOptions(const ParsedArgs& p, ServerCliOptions& opt) {
    if (auto cfg = p.value("config"); cfg && !cfg->empty()) {
        opt.configPath = *cfg;
        std::string err;
        if (!applyConfigJson(opt.configPath, opt, err)) {
            logging::console().error("config", err);
            return false;
        }
    }

    if (opt.configuredEndpoints) {
        for (const char* name : kEndpointFlags) {
            if (p.is_flag_set(name)) {
                logging::console().error("config", "configure OneBot endpoints in the JSON file, not with CLI endpoint flags");
                return false;
            }
        }
    }

    if (p.is_flag_set("check-config")) opt.checkConfig = true;
    if (auto v = p.value("init-config")) opt.initConfigPath = *v;
    if (auto v = p.value("host")) opt.ob11.host = *v;
    if (auto v = p.value_as<std::uint16_t>("http-port")) opt.ob11.httpPort = *v;
    if (auto v = p.value_as<std::uint16_t>("ws-port")) opt.ob11.wsPort = *v;
    if (p.is_flag_set("share-port")) opt.ob11.sharePort = true;
    if (p.is_flag_set("no-http")) opt.ob11.enableHttp = false;
    if (p.is_flag_set("no-ws")) opt.ob11.enableWs = false;
    if (auto v = p.value("token")) opt.ob11.accessToken = *v;
    if (auto v = p.value("post-format")) opt.ob11.postFormat = (*v == "cq") ? "string" : *v;
    if (auto ov = p.option("reverse-ws"); ov && ov->get().is_set()) {
        for (const auto& u : ov->get().values) opt.ob11.reverseWsUrls.push_back(u);
    }
    if (auto ov = p.option("webhook"); ov && ov->get().is_set()) {
        for (const auto& u : ov->get().values) opt.ob11.httpPostUrls.push_back(u);
    }
    if (auto v = p.value("webhook-secret")) opt.ob11.webhookSecret = *v;
    if (auto v = p.value_as<std::uint32_t>("heartbeat-ms")) opt.ob11.heartbeatIntervalMs = *v;
    if (p.is_flag_set("no-heartbeat")) opt.ob11.enableHeartbeats = false;

    if (auto v = p.value("sign-url")) { opt.signUrl = *v; opt.signUrlFromCli = true; }
    if (auto v = p.value("sign-api-key")) opt.signApiKey = *v;
    if (auto v = p.value("msf-host")) opt.msfHost = *v;
    if (auto v = p.value_as<std::uint16_t>("msf-port")) opt.msfPort = *v;
    if (auto v = p.value("proxy")) {
        if (!parseHostPort(*v, opt.proxyHost, opt.proxyPort)) {
            logging::console().error("config", "--proxy must be HOST:PORT");
            return false;
        }
    }
    if (auto v = p.value("platform")) opt.platformName = *v;
    if (auto v = p.value("device-name")) opt.deviceName = *v;
    if (auto v = p.value("guid")) opt.guidHex = *v;
    if (auto v = p.value("keystore")) opt.keystorePath = *v;
    if (p.is_flag_set("no-auto-login")) opt.autoLogin = false;
    if (p.is_flag_set("defer-login")) opt.deferLogin = true;

    if (p.is_flag_set("suki-command") && p.is_flag_set("no-suki-command")) {
        logging::console().error("config", "cannot pass both --suki-command and --no-suki-command");
        return false;
    }
    if (p.is_flag_set("suki-command")) { opt.sukiCommand = true; opt.sukiCommandExplicit = true; }
    if (p.is_flag_set("no-suki-command")) {
        opt.sukiCommand = false;
        opt.sukiCommandExplicit = true;
        opt.sukiCommandForcedOff = true;
    }
    if (p.is_flag_set("auto-save-flash") && p.is_flag_set("no-auto-save-flash")) {
        logging::console().error("config", "cannot pass both --auto-save-flash and --no-auto-save-flash");
        return false;
    }
    if (p.is_flag_set("auto-save-flash")) { opt.autoSaveFlash = true; opt.autoSaveFlashExplicit = true; }
    if (p.is_flag_set("no-auto-save-flash")) { opt.autoSaveFlash = false; opt.autoSaveFlashExplicit = true; }
    if (auto v = p.value("flash-save-dir")) opt.flashSaveDir = *v;

    if (auto v = p.value("qr-file")) opt.qrFile = *v;
    if (p.is_flag_set("keep-qr")) opt.keepQr = true;
    if (auto v = p.value("qr-style")) {
        opt.qrStyleExplicit = true;
        opt.qrAscii = (*v == "ascii");
        opt.qrNoColor = (*v == "plain");
        opt.qrColorExplicit = (*v == "color");
    }
    if (p.is_flag_set("qr-ascii")) opt.qrAscii = true;
    if (p.is_flag_set("qr-no-color")) opt.qrNoColor = true;
    if (p.is_flag_set("qr-color")) {
        opt.qrColorExplicit = true;
        opt.qrNoColor = false;
        opt.qrAscii = false;
    }
    if (p.is_flag_set("no-auto-refresh")) opt.autoRefresh = false;
    if (auto v = p.value_as<int>("max-refresh")) opt.maxRefresh = *v;
    if (auto v = p.value_as<int>("qr-lifetime")) opt.qrLifetimeSeconds = *v;
    if (auto v = p.value_as<int>("qr-poll-interval")) opt.pollIntervalSeconds = *v;
    if (auto v = p.value_as<int>("sso-heartbeat")) opt.ssoHeartbeatSeconds = *v;

    if (auto v = p.value("mgmt-host")) opt.mgmtHost = *v;
    if (auto v = p.value_as<std::uint16_t>("mgmt-port")) {
        if (*v == 0) {
            logging::console().error("config", "--mgmt-port must be between 1 and 65535");
            return false;
        }
        opt.mgmtPort = *v;
    }
    if (auto v = p.value("mgmt-token")) opt.mgmtToken = *v;

    if (const char* key = std::getenv("DEEPSUKI_QSIGN_API_TOKEN"); key && *key) opt.signApiKey = key;
    if (!isValidSignApiKey(opt.signApiKey)) {
        logging::console().error("config", "invalid signing API key");
        return false;
    }
    if (!opt.guidHex.empty() && !parseGuidHex(opt.guidHex).has_value()) {
        logging::console().error("config", "--guid must be 32 hexadecimal characters");
        return false;
    }
    if (opt.ob11.postFormat != "array" && opt.ob11.postFormat != "string") {
        logging::console().error("config", "post_format must be 'array' or 'string'");
        return false;
    }
    if (!isValidPlatform(opt.platformName)) {
        logging::console().error("config", "--platform must be one of: linux-latest, windows-latest, linux, windows, macos");
        return false;
    }
    if (opt.maxRefresh < 0 || opt.qrLifetimeSeconds < 15 || opt.pollIntervalSeconds < 1 || opt.ssoHeartbeatSeconds < 0) {
        logging::console().error("config", "invalid refresh, QR timer, or heartbeat interval");
        return false;
    }
    return true;
}

int executeServerAction(const ParsedArgs& p, bool consoleTty) {
    ServerCliOptions opt;
    if (!populateServerOptions(p, opt)) return 2;
    if (opt.checkConfig) return checkConfig(opt);
    if (!opt.initConfigPath.empty()) return initConfig(opt);
    return runServer(opt, consoleTty);
}

} // namespace

int runCli(int argc, char** argv, bool consoleTty) {
    auto app = buildOneBotCli(OneBotCliHandlers{
        .run = [consoleTty](const ParsedArgs& p) { return executeServerAction(p, consoleTty); },
        .version = [](const ParsedArgs&) {
            std::cout << "qqnt_onebot " << kFrameworkVersion << '\n';
            return 0;
        },
        .config_init = cmdConfigInit,
        .config_check = cmdConfigCheck,
        .config_show = cmdConfigShow,
        .config_get = cmdConfigGet,
        .config_set = cmdConfigSet,
        .config_unset = cmdConfigUnset,
        .endpoint_list = cmdEndpointList,
        .endpoint_add = cmdEndpointAdd,
        .endpoint_set = cmdEndpointSet,
        .endpoint_enable = [](const ParsedArgs& p) { return cmdEndpointToggle(p, true); },
        .endpoint_disable = [](const ParsedArgs& p) { return cmdEndpointToggle(p, false); },
        .endpoint_remove = cmdEndpointRemove,
        .device_show = cmdDeviceShow,
        .device_regen_guid = cmdDeviceRegenGuid,
        .keystore_status = cmdKeystoreStatus,
        .keystore_clear = cmdKeystoreClear,
        .control_capabilities = cmdControlCapabilities,
        .control_status = cmdControlStatus,
        .control_logs = cmdControlLogs,
        .control_login = cmdControlLogin,
        .control_logout = cmdControlLogout,
        .control_qr = cmdControlQr,
        .control_suki = cmdControlSuki,
    });
    return app.run(argc, argv);
}

} // namespace deepsuki::qqnt::cli::onebot
