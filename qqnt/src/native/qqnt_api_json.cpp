#include <nlohmann/json.hpp>

import std;
import deepsuki.qqnt.milky.server;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.session.bot_session_types;

import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.session.bot_session;

#include "qqnt_api_internal.hpp"

namespace deepsuki::qqnt::native_detail {
namespace {

std::expected<nlohmann::json, std::string> parseObjectOrError(
    const char* config_json,
    std::string_view error) {
    nlohmann::json cfg = nlohmann::json::object();
    if (config_json && config_json[0] != '\0') {
        cfg = nlohmann::json::parse(config_json, nullptr, false);
        if (cfg.is_discarded() || !cfg.is_object()) {
            return std::unexpected(std::string(error));
        }
    }
    return cfg;
}
}  // namespace

std::expected<NativeCreateConfig, std::string> parseCreateConfig(const char* config_json) {
    auto parsedJson = parseObjectOrError(config_json, "Invalid config_json");
    if (!parsedJson.has_value()) {
        return std::unexpected(parsedJson.error());
    }
    const auto& cfgJson = *parsedJson;

    NativeCreateConfig out;
    if (cfgJson.contains("msf_host") && cfgJson["msf_host"].is_string()) {
        out.session.transport.msf.host = cfgJson["msf_host"].get<std::string>();
    }
    if (cfgJson.contains("msf_port") && cfgJson["msf_port"].is_number_unsigned()) {
        out.session.transport.msf.port = cfgJson["msf_port"].get<uint16_t>();
    }
    if (cfgJson.contains("sign_url") && cfgJson["sign_url"].is_string()) {
        out.session.transport.signUrl = cfgJson["sign_url"].get<std::string>();
    }
    if (cfgJson.contains("sign_api_key") && cfgJson["sign_api_key"].is_string()) {
        out.session.transport.signApiKey = cfgJson["sign_api_key"].get<std::string>();
    }
    if (cfgJson.contains("device_name") && cfgJson["device_name"].is_string()) {
        out.session.deviceName = cfgJson["device_name"].get<std::string>();
    }
    if (cfgJson.contains("protocol") && cfgJson["protocol"].is_string()) {
        const auto proto = cfgJson["protocol"].get<std::string>();
        if (proto == "linux") {
            out.session.transport.profile = platform::ClientProfile::linux();
        } else if (proto == "macos") {
            out.session.transport.profile = platform::ClientProfile::macos();
        } else {
            out.session.transport.profile = platform::ClientProfile::windows();
        }
    }
    if (cfgJson.contains("suki_command")) {
        if (!cfgJson["suki_command"].is_boolean()) {
            return std::unexpected("suki_command must be a boolean");
        }
        out.sukiCommand = cfgJson["suki_command"].get<bool>();
    }
    if (cfgJson.contains("report_self_message")) {
        if (!cfgJson["report_self_message"].is_boolean()) {
            return std::unexpected("report_self_message must be a boolean");
        }
        out.reportSelfMessage = cfgJson["report_self_message"].get<bool>();
    }
    return out;
}

std::expected<onebot11::OneBot11Config, std::string> parseOneBot11Config(const char* config_json) {
    auto parsedJson = parseObjectOrError(config_json, "Invalid OneBot11 config_json");
    if (!parsedJson.has_value()) {
        return std::unexpected(parsedJson.error());
    }
    const auto& cfgJson = *parsedJson;

    onebot11::OneBot11Config cfg;
    if (cfgJson.contains("host") && cfgJson["host"].is_string()) cfg.host = cfgJson["host"].get<std::string>();
    if (cfgJson.contains("http_port") && cfgJson["http_port"].is_number_unsigned()) cfg.httpPort = cfgJson["http_port"].get<uint16_t>();
    if (cfgJson.contains("ws_port") && cfgJson["ws_port"].is_number_unsigned()) cfg.wsPort = cfgJson["ws_port"].get<uint16_t>();
    if (cfgJson.contains("share_port") && cfgJson["share_port"].is_boolean()) cfg.sharePort = cfgJson["share_port"].get<bool>();
    if (cfgJson.contains("access_token") && cfgJson["access_token"].is_string()) cfg.accessToken = cfgJson["access_token"].get<std::string>();
    if (cfgJson.contains("report_self_message")) {
        if (!cfgJson["report_self_message"].is_boolean()) {
            return std::unexpected("report_self_message must be a boolean");
        }
        cfg.reportSelfMessage = cfgJson["report_self_message"].get<bool>();
    }
    return cfg;
}

std::expected<milky::MilkyConfig, std::string> parseMilkyConfig(const char* config_json) {
    auto parsedJson = parseObjectOrError(config_json, "Invalid Milky config_json");
    if (!parsedJson.has_value()) {
        return std::unexpected(parsedJson.error());
    }
    const auto& cfgJson = *parsedJson;

    milky::MilkyConfig cfg;
    if (cfgJson.contains("host") && cfgJson["host"].is_string()) cfg.host = cfgJson["host"].get<std::string>();
    if (cfgJson.contains("port") && cfgJson["port"].is_number_unsigned()) cfg.port = cfgJson["port"].get<uint16_t>();
    if (cfgJson.contains("access_token") && cfgJson["access_token"].is_string()) cfg.accessToken = cfgJson["access_token"].get<std::string>();
    if (cfgJson.contains("report_self_message")) {
        if (!cfgJson["report_self_message"].is_boolean()) {
            return std::unexpected("report_self_message must be a boolean");
        }
        cfg.reportSelfMessage = cfgJson["report_self_message"].get<bool>();
    }
    return cfg;
}

}  // namespace deepsuki::qqnt::native_detail
