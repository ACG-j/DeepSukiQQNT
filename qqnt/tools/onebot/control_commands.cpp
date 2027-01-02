#include "control_commands.hpp"

#include <cstdint>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <future>
#include <iostream>
#include <memory>
#include <unordered_map>
#include <vector>

import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.net.async_http;
import deepsuki.qqnt.net.http;

import mcpplibs.mwrap.trantor;
import nlohmann.json;
import mcpplibs.cmdline;

namespace deepsuki::qqnt::cli::onebot {

namespace {

using Json = nlohmann::json;
using mcpplibs::cmdline::ParsedArgs;

std::expected<std::vector<std::uint8_t>, std::string> decodeBase64(std::string_view input) {
    auto value = [](unsigned char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<std::uint8_t> out;
    out.reserve((input.size() / 4) * 3);
    int acc = 0;
    int bits = -8;
    for (unsigned char c : input) {
        if (c == '=' || c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
        const int v = value(c);
        if (v < 0) return std::unexpected("invalid base64 data from management API");
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<std::uint8_t>((acc >> bits) & 0xff));
            bits -= 8;
        }
    }
    return out;
}

std::expected<std::pair<std::string, std::string>, std::string> resolveManagementTarget(const ParsedArgs& p) {
    std::string token = p.value("mgmt-token").value_or(std::string{});
    if (token.empty()) {
        if (const char* env = std::getenv("DEEPSUKI_QQNT_MANAGEMENT_TOKEN"); env && *env) token = env;
    }
    if (token.empty()) {
        return std::unexpected("management token required (--mgmt-token or DEEPSUKI_QQNT_MANAGEMENT_TOKEN)");
    }

    if (auto url = p.value("mgmt-url"); url && !url->empty()) {
        auto parsed = net::parseSimpleUrl(*url);
        if (!parsed || (parsed->scheme != "http" && parsed->scheme != "https")) {
            return std::unexpected("invalid --mgmt-url (must be http:// or https://)");
        }
        std::string base = *url;
        while (!base.empty() && base.back() == '/') base.pop_back();
        return std::pair{base, token};
    }

    std::string host = p.value("mgmt-host").value_or(std::string{});
    if (host.empty()) {
        if (const char* env = std::getenv("DEEPSUKI_QQNT_MANAGEMENT_HOST"); env && *env) host = env;
        else host = "127.0.0.1";
    }
    std::uint16_t port = 6098;
    if (auto portOpt = p.value_as<std::uint16_t>("mgmt-port")) {
        if (*portOpt == 0) return std::unexpected("invalid --mgmt-port");
        port = *portOpt;
    } else if (const char* env = std::getenv("DEEPSUKI_QQNT_MANAGEMENT_PORT"); env && *env) {
        const auto parsed = std::strtoul(env, nullptr, 10);
        if (parsed == 0 || parsed > 65535) return std::unexpected("invalid DEEPSUKI_QQNT_MANAGEMENT_PORT");
        port = static_cast<std::uint16_t>(parsed);
    }
    const std::string formattedHost = host.find(':') != std::string::npos ? ("[" + host + "]") : host;
    return std::pair{"http://" + formattedHost + ":" + std::to_string(port), token};
}

std::expected<Json, std::string> callManagementApi(
    const ParsedArgs& p,
    const std::string& method,
    const std::string& path,
    const std::optional<Json>& body = std::nullopt) {
    auto target = resolveManagementTarget(p);
    if (!target) return std::unexpected(target.error());
    const auto& [baseUrl, token] = *target;

    std::unordered_map<std::string, std::string> headers{
        {"Authorization", "Bearer " + token},
        {"Accept", "application/json"},
    };
    std::string payload;
    if (body.has_value()) {
        payload = body->dump();
        headers["Content-Type"] = "application/json";
    }

    trantor::EventLoopThread loopThread("DeepSukiCliMgmt");
    loopThread.run();
    auto* loop = loopThread.getLoop();

    auto promise = std::make_shared<std::promise<std::expected<net::AsyncHttpResponse, std::string>>>();
    auto future = promise->get_future();
    net::asyncHttp(loop, method, baseUrl + path, std::move(headers), std::move(payload),
                   4 * 1024 * 1024,
                   [promise](std::expected<net::AsyncHttpResponse, std::string> resp) {
                       promise->set_value(std::move(resp));
                   },
                   {}, 15.0);
    auto response = future.get();
    if (!response) return std::unexpected("management request failed: " + response.error());

    auto parsed = Json::parse(response->body, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return std::unexpected("invalid JSON response (HTTP " + std::to_string(response->status) + ")");
    }
    if (response->status < 200 || response->status >= 300 || parsed.value("retcode", 0) != 0) {
        const auto msg = parsed.value("message", parsed.value("wording", std::string("request rejected")));
        return std::unexpected("management error (HTTP " + std::to_string(response->status) + "): " + msg);
    }
    return parsed.value("data", Json::object());
}

} // namespace

int cmdControlCapabilities(const ParsedArgs& p) {
    auto data = callManagementApi(p, "GET", "/management/capabilities");
    if (!data) { logging::console().error("control", data.error()); return 1; }
    std::cout << data->dump(2) << '\n';
    return 0;
}

int cmdControlStatus(const ParsedArgs& p) {
    auto data = callManagementApi(p, "GET", "/management/status");
    if (!data) { logging::console().error("control", data.error()); return 1; }
    if (p.is_flag_set("json")) {
        std::cout << data->dump(2) << '\n';
        return 0;
    }
    std::cout << "state:        " << data->value("state", std::string("unknown")) << '\n'
              << "online:       " << (data->value("online", false) ? "yes" : "no") << '\n'
              << "reconnecting: " << (data->value("reconnecting", false) ? "yes" : "no") << '\n'
              << "sign_url:     " << data->value("sign_url", std::string{})
              << (data->value("sign_url_from_cli", false) ? " (cli override)" : "") << '\n';
    return 0;
}

int cmdControlLogs(const ParsedArgs& p) {
    auto data = callManagementApi(p, "GET", "/management/logs");
    if (!data) { logging::console().error("control", data.error()); return 1; }
    if (p.is_flag_set("json")) {
        std::cout << data->dump(2) << '\n';
        return 0;
    }
    const auto limit = p.value_as<std::size_t>("limit").value_or(50);
    if (!data->contains("items") || !(*data)["items"].is_array()) {
        std::cout << data->dump(2) << '\n';
        return 0;
    }
    const auto& items = (*data)["items"];
    const std::size_t start = items.size() > limit ? items.size() - limit : 0;
    for (std::size_t i = start; i < items.size(); ++i) {
        const auto& e = items[i];
        const auto category = e.value("category", std::string{});
        std::cout << "[" << e.value("time", std::int64_t{0}) << "] "
                  << e.value("level", std::string("info"));
        if (!category.empty()) std::cout << " [" << category << "]";
        std::cout << " " << e.value("message", std::string{}) << '\n';
    }
    return 0;
}

int cmdControlLogin(const ParsedArgs& p) {
    auto data = callManagementApi(p, "POST", "/management/login/start", Json::object());
    if (!data) { logging::console().error("control", data.error()); return 1; }
    logging::console().success("control", "QR login requested");
    return 0;
}

int cmdControlLogout(const ParsedArgs& p) {
    const bool startLogin = !p.is_flag_set("no-login");
    auto data = callManagementApi(p, "POST", "/management/logout", Json{{"start_login", startLogin}});
    if (!data) { logging::console().error("control", data.error()); return 1; }
    logging::console().success("control", startLogin ? "logged out and started QR login" : "logged out");
    return 0;
}

int cmdControlQr(const ParsedArgs& p) {
    auto data = callManagementApi(p, "GET", "/management/qr");
    if (!data) { logging::console().error("control", data.error()); return 1; }
    if (!data->contains("png_base64") || !(*data)["png_base64"].is_string()) {
        logging::console().error("control", "QR response missing png_base64");
        return 1;
    }
    auto bytes = decodeBase64((*data)["png_base64"].get<std::string>());
    if (!bytes) { logging::console().error("control", bytes.error()); return 1; }
    const std::string output = p.value("output").value_or("qrcode.png");
    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if (!out || !out.write(reinterpret_cast<const char*>(bytes->data()), static_cast<std::streamsize>(bytes->size()))) {
        logging::console().error("control", "failed to write QR PNG to: " + output);
        return 1;
    }
    logging::console().success("control", "saved QR PNG to: " + output);
    return 0;
}

int cmdControlSuki(const ParsedArgs& p) {
    const std::string mode = p.positional(0);
    if (mode.empty()) {
        auto data = callManagementApi(p, "GET", "/management/suki");
        if (!data) { logging::console().error("control", data.error()); return 1; }
        std::cout << "enabled:    " << (data->value("enabled", false) ? "on" : "off") << '\n'
                  << "active:     " << (data->value("active", false) ? "on" : "off") << '\n'
                  << "forced_off: " << (data->value("forced_off", false) ? "yes" : "no") << '\n';
        return 0;
    }
    auto current = callManagementApi(p, "GET", "/management/suki");
    if (!current) { logging::console().error("control", current.error()); return 1; }
    const std::string rev = current->value("revision", std::string{});
    auto saved = callManagementApi(p, "POST", "/management/suki/save",
                                   Json{{"revision", rev}, {"enabled", mode == "on"}});
    if (!saved) { logging::console().error("control", saved.error()); return 1; }
    logging::console().success("control", std::string("#suki command is now ") +
                                          (saved->value("active", false) ? "on" : "off"));
    return 0;
}

} // namespace deepsuki::qqnt::cli::onebot
