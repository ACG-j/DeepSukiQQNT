#include "config_store.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

#ifdef _WIN32
#include <windows.h>
#endif

import deepsuki.qqnt.management.config;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.onebot11.config;

namespace deepsuki::qqnt::cli::onebot {

namespace {

std::string randomHex16() {
    static constexpr char kHex[] = "0123456789abcdef";
    std::random_device rd;
    std::array<unsigned char, 16> bytes{};
    for (auto& b : bytes) b = static_cast<unsigned char>(rd() & 0xffu);
    std::string out;
    out.reserve(32);
    for (auto b : bytes) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0f]);
    }
    return out;
}

} // namespace

std::string resolveConfigPath(const std::optional<std::string>& configOpt,
                              std::string_view positionalPath) {
    if (!positionalPath.empty()) return std::string(positionalPath);
    if (configOpt && !configOpt->empty()) return *configOpt;
    return "config.json";
}

std::string resolveKeystorePath(const std::optional<std::string>& configOpt,
                                const std::string& explicitPath) {
    if (!explicitPath.empty()) return explicitPath;
    if (configOpt && !configOpt->empty()) {
        if (auto doc = loadConfigDoc(*configOpt); doc && doc->contains("qq") && (*doc)["qq"].is_object()) {
            const auto ks = (*doc)["qq"].value("keystore", std::string{});
            if (!ks.empty()) return ks;
        }
        const auto parent = std::filesystem::path(*configOpt).parent_path();
        return (parent.empty() ? std::filesystem::path("keystore.json") : parent / "keystore.json").string();
    }
    return "keystore.json";
}

std::expected<Json, std::string> loadConfigDoc(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::unexpected("could not open config file: " + path);
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() > 1024 * 1024) return std::unexpected("config file exceeds 1 MiB limit: " + path);
    auto doc = Json::parse(bytes, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return std::unexpected("invalid JSON config file: " + path);
    }
    return doc;
}

std::expected<void, std::string> writeConfigDocAtomic(const std::string& path, const Json& doc) {
    const std::filesystem::path target(path);
    const auto parent = target.parent_path();
    std::error_code ec;
    if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
        std::filesystem::create_directories(parent, ec);
        if (ec) return std::unexpected("failed to create config directory: " + parent.string());
    }
    const auto temp = (parent.empty() ? std::filesystem::path(".") : parent) /
                      (target.filename().string() + "." + randomHex16() + ".tmp");
    const std::string bytes = doc.dump(2) + "\n";
    const bool existed = std::filesystem::exists(target, ec);
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        std::error_code permEc;
        if (out) {
            std::filesystem::permissions(
                temp,
                std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                std::filesystem::perm_options::replace, permEc);
        }
        if (!out || permEc || !(out << bytes) || !out.flush()) {
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return std::unexpected("failed to write config file: " + path);
        }
    }
    if (existed) {
        auto perms = std::filesystem::status(target, ec).permissions();
        if (!ec) std::filesystem::permissions(temp, perms, ec);
        if (ec) {
            std::error_code ignored;
            std::filesystem::remove(temp, ignored);
            return std::unexpected("failed to preserve config permissions: " + path);
        }
    }
#ifdef _WIN32
    if (!MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return std::unexpected("failed to replace config file: " + path);
    }
#else
    std::filesystem::rename(temp, target, ec);
    if (ec) {
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return std::unexpected("failed to replace config file: " + path);
    }
#endif
    return {};
}

std::expected<void, std::string> validateEndpointsDoc(const Json& onebot) {
    auto endpoints = onebot11::parseEndpoints(onebot);
    if (!endpoints) return std::unexpected(endpoints.error());
    for (const auto& ep : *endpoints) {
        if ((ep.server.enableHttp || ep.server.enableWs) &&
            ep.server.host != "127.0.0.1" && ep.server.host != "::1" &&
            ep.server.accessToken.empty()) {
            return std::unexpected("non-loopback endpoint '" + ep.name + "' requires an access_token");
        }
    }
    return {};
}

std::expected<bool, std::string> parseBoolText(std::string_view value) {
    const auto lower = net::toLowerAscii(value);
    if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") return true;
    if (lower == "false" || lower == "0" || lower == "no" || lower == "off") return false;
    return std::unexpected("expected boolean (true|false|on|off|1|0), got: " + std::string(value));
}

bool isValidSignApiKey(std::string_view key) {
    return key.size() <= 512 && std::all_of(key.begin(), key.end(),
        [](unsigned char c) { return c >= 0x21 && c <= 0x7e; });
}

bool isValidSignUrl(std::string_view url) {
    if (url.empty()) return true;
    auto parsed = net::parseSimpleUrl(url);
    return parsed && (parsed->scheme == "http" || parsed->scheme == "https") &&
           url.find('?') == std::string_view::npos;
}

bool isValidPlatform(std::string_view platform) {
    return platform == "linux-latest" || platform == "windows-latest" ||
           platform == "linux" || platform == "windows" || platform == "macos";
}

Json redactEndpointForDisplay(const Json& endpoint) {
    if (!endpoint.is_object()) return endpoint;
    Json copy = endpoint;
    for (const auto* key : {"access_token", "webhook_secret"}) {
        const bool isSet = copy.contains(key) && copy[key].is_string() &&
                           !copy[key].get<std::string>().empty();
        copy.erase(key);
        copy[std::string(key) + "_set"] = isSet;
    }
    if (copy.contains("url") && copy["url"].is_string()) {
        auto [safeUrl, hidden] = management::redactSignUrlForDisplay(copy["url"].get<std::string>());
        copy["url"] = safeUrl;
        if (hidden) copy["url_secret_hidden"] = true;
    }
    return copy;
}

Json redactConfigForDisplay(const Json& doc) {
    Json copy = doc;
    if (copy.contains("onebot") && copy["onebot"].is_object() &&
        copy["onebot"].contains("endpoints") && copy["onebot"]["endpoints"].is_array()) {
        Json sanitized = Json::array();
        for (const auto& ep : copy["onebot"]["endpoints"]) {
            sanitized.push_back(redactEndpointForDisplay(ep));
        }
        copy["onebot"]["endpoints"] = std::move(sanitized);
    }
    if (copy.contains("qq") && copy["qq"].is_object()) {
        auto& qq = copy["qq"];
        if (qq.contains("sign_api_key")) {
            const bool isSet = qq["sign_api_key"].is_string() &&
                               !qq["sign_api_key"].get<std::string>().empty();
            qq.erase("sign_api_key");
            qq["sign_api_key_set"] = isSet;
        }
        if (qq.contains("sign_url") && qq["sign_url"].is_string()) {
            auto [safeUrl, hidden] = management::redactSignUrlForDisplay(qq["sign_url"].get<std::string>());
            qq["sign_url"] = safeUrl;
            if (hidden) qq["sign_url_hidden"] = true;
        }
    }
    return copy;
}

} // namespace deepsuki::qqnt::cli::onebot
