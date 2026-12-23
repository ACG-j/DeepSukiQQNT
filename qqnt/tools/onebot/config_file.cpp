#include "config_file.hpp"
#include "options.hpp"
#include "option_values.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

import deepsuki.qqnt.device_identity;
import deepsuki.qqnt.logging.console_logger;

namespace deepsuki::qqnt::cli::onebot {

namespace {

nlohmann::json buildConfigJson(const ServerCliOptions& opt) {
    return {
        {"onebot", {{"endpoints", nlohmann::json::array({
            {{"name", "http"}, {"type", "http"}, {"host", "127.0.0.1"}, {"port", 5700},
             {"access_token", ""}, {"report_self_message", false}},
            {{"name", "ws"}, {"type", "ws"}, {"host", "127.0.0.1"}, {"port", 6700},
             {"access_token", ""}, {"post_format", "array"}, {"heartbeat_ms", 30000},
             {"report_self_message", false}},
            {{"name", "reverse-ws"}, {"type", "reverse_ws"}, {"enabled", false},
             {"url", "ws://127.0.0.1:8082/ws"}, {"access_token", ""}, {"post_format", "array"},
             {"reconnect_ms", 5000}, {"report_self_message", false}},
            {{"name", "reverse-http"}, {"type", "reverse_http"}, {"enabled", false},
             {"url", "http://127.0.0.1:8080/onebot"}, {"access_token", ""}, {"webhook_secret", ""},
             {"post_format", "array"}, {"report_self_message", false}}
        })}}},
        {"qq", {
            {"platform", opt.platformName},
            {"device_name", opt.deviceName},
            {"guid", opt.guidHex},
            {"keystore", opt.keystorePath.empty() ? "keystore.json" : opt.keystorePath},
            {"auto_login", opt.autoLogin},
            {"suki_command", opt.sukiCommand},
            {"auto_save_flash", opt.autoSaveFlash},
            {"flash_save_dir", opt.flashSaveDir.empty() ? "flash_images" : opt.flashSaveDir},
            {"sign_url", opt.signUrl},
            {"sign_api_key", ""},
            {"msf_host", opt.msfHost},
            {"msf_port", opt.msfPort},
            {"proxy", opt.proxyHost.empty() ? "" : (opt.proxyHost + ":" + std::to_string(opt.proxyPort))},
            {"qr_lifetime_seconds", opt.qrLifetimeSeconds},
            {"qr_poll_interval_seconds", opt.pollIntervalSeconds},
            {"heartbeat_seconds", opt.ssoHeartbeatSeconds},
        }},
        {"qr", {
            {"file", opt.qrFile},
            {"keep_file", opt.keepQr},
            {"style", opt.qrAscii ? "ascii" : (opt.qrNoColor ? "plain" : "color")},
            {"auto_refresh", opt.autoRefresh},
            {"max_refresh", opt.maxRefresh},
        }},
    };
}

} // namespace

bool applyConfigJson(const std::string& path, ServerCliOptions& opt, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "could not open config file: " + path;
        return false;
    }
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        error = "invalid JSON config file: " + path;
        return false;
    }
    if (j.contains("onebot")) {
        auto endpoints = onebot11::parseEndpoints(j["onebot"]);
        if (!endpoints) { error = endpoints.error(); return false; }
        opt.endpoints = std::move(*endpoints);
        opt.configuredEndpoints = true;
    }
    if (j.contains("qq") && j["qq"].is_object()) {
        const auto& qq = j["qq"];
        if (qq.contains("platform") && qq["platform"].is_string()) opt.platformName = qq["platform"].get<std::string>();
        if (qq.contains("device_name") && qq["device_name"].is_string()) opt.deviceName = qq["device_name"].get<std::string>();
        if (qq.contains("guid") && qq["guid"].is_string()) opt.guidHex = qq["guid"].get<std::string>();
        if (qq.contains("keystore") && qq["keystore"].is_string()) opt.keystorePath = qq["keystore"].get<std::string>();
        if (qq.contains("auto_login") && qq["auto_login"].is_boolean()) opt.autoLogin = qq["auto_login"].get<bool>();
        if (qq.contains("suki_command")) {
            if (!qq["suki_command"].is_boolean()) {
                error = "qq.suki_command must be a boolean";
                return false;
            }
            opt.sukiCommand = qq["suki_command"].get<bool>();
        }
        if (qq.contains("auto_save_flash")) {
            if (!qq["auto_save_flash"].is_boolean()) {
                error = "qq.auto_save_flash must be a boolean";
                return false;
            }
            opt.autoSaveFlash = qq["auto_save_flash"].get<bool>();
        }
        if (qq.contains("flash_save_dir")) {
            if (!qq["flash_save_dir"].is_string()) {
                error = "qq.flash_save_dir must be a string";
                return false;
            }
            opt.flashSaveDir = qq["flash_save_dir"].get<std::string>();
        }
        if (qq.contains("sign_url") && qq["sign_url"].is_string()) opt.signUrl = qq["sign_url"].get<std::string>();
        if (qq.contains("sign_api_key")) {
            if (!qq["sign_api_key"].is_string()) { error = "qq.sign_api_key must be a string"; return false; }
            opt.signApiKey = qq["sign_api_key"].get<std::string>();
        }
        if (qq.contains("msf_host") && qq["msf_host"].is_string()) opt.msfHost = qq["msf_host"].get<std::string>();
        if (qq.contains("msf_port") && qq["msf_port"].is_number_unsigned()) opt.msfPort = qq["msf_port"].get<std::uint16_t>();
        if (qq.contains("proxy") && qq["proxy"].is_string()) {
            const auto p = qq["proxy"].get<std::string>();
            if (!p.empty() && !parseHostPort(p, opt.proxyHost, opt.proxyPort)) {
                error = "invalid qq.proxy in config (must be HOST:PORT)";
                return false;
            }
        }
        if (qq.contains("qr_lifetime_seconds") && qq["qr_lifetime_seconds"].is_number_integer()) {
            opt.qrLifetimeSeconds = qq["qr_lifetime_seconds"].get<int>();
        }
        if (qq.contains("qr_poll_interval_seconds") && qq["qr_poll_interval_seconds"].is_number_integer()) {
            opt.pollIntervalSeconds = qq["qr_poll_interval_seconds"].get<int>();
        }
        if (qq.contains("heartbeat_seconds") && qq["heartbeat_seconds"].is_number_integer()) {
            opt.ssoHeartbeatSeconds = qq["heartbeat_seconds"].get<int>();
        }
    }
    if (j.contains("qr") && j["qr"].is_object()) {
        const auto& qr = j["qr"];
        if (qr.contains("file") && qr["file"].is_string()) opt.qrFile = qr["file"].get<std::string>();
        if (qr.contains("keep_file") && qr["keep_file"].is_boolean()) opt.keepQr = qr["keep_file"].get<bool>();
        if (qr.contains("style") && qr["style"].is_string()) {
            const auto s = qr["style"].get<std::string>();
            if (s == "ascii") opt.qrAscii = true;
            else if (s == "plain") opt.qrNoColor = true;
            else if (s == "color") opt.qrColorExplicit = true;
        }
        if (qr.contains("auto_refresh") && qr["auto_refresh"].is_boolean()) opt.autoRefresh = qr["auto_refresh"].get<bool>();
        if (qr.contains("max_refresh") && qr["max_refresh"].is_number_integer()) opt.maxRefresh = qr["max_refresh"].get<int>();
    }
    return true;
}

int checkConfig(const ServerCliOptions& opt) {
    if (opt.configPath.empty()) {
        logging::console().error("config", "--check-config requires --config");
        return 2;
    }
    logging::console().success("config", "valid; OneBot endpoints: " + std::to_string(opt.endpoints.size()));
    return 0;
}

int initConfig(ServerCliOptions& opt) {
    if (opt.guidHex.empty()) {
        if (auto dev = DeviceIdentity::generateRandom(opt.deviceName)) {
            opt.guidHex = toHex(dev->guid);
        }
    }
    std::ofstream out(opt.initConfigPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        logging::console().error("config", "failed to write " + opt.initConfigPath);
        return 1;
    }
    out << buildConfigJson(opt).dump(2) << "\n";
    logging::console().success("config", "wrote template configuration to: " + opt.initConfigPath);
    return 0;
}

} // namespace deepsuki::qqnt::cli::onebot
