module deepsuki.qqnt.cli.onebot;

import std;
import :config_commands;
import :config_file;
import :config_store;
import :options;
import :option_values;
import deepsuki.qqnt.device_identity;
import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.management.config;
import mcpplibs.cmdline;

namespace deepsuki::qqnt::cli::onebot {

namespace {

using mcpplibs::cmdline::ParsedArgs;

std::expected<long, std::string> parseIntRange(std::string_view text, long minVal, long maxVal) {
    long v = 0;
    const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
    if (ec != std::errc{} || end != text.data() + text.size() || v < minVal || v > maxVal) {
        return std::unexpected("expected integer in range [" + std::to_string(minVal) +
                               ", " + std::to_string(maxVal) + "], got: " + std::string(text));
    }
    return v;
}

std::expected<void, std::string> splitKey(std::string_view key, std::string& section, std::string& field) {
    const auto dot = key.find('.');
    if (dot == std::string_view::npos || dot == 0 || dot + 1 >= key.size()) {
        return std::unexpected("key must be <section>.<field> (e.g. qq.sign_url, qr.style)");
    }
    section = std::string(key.substr(0, dot));
    field = std::string(key.substr(dot + 1));
    return {};
}

std::expected<void, std::string> setConfigField(Json& doc, std::string_view key, std::string_view value) {
    std::string section, field;
    if (auto ok = splitKey(key, section, field); !ok) return ok;
    if (section != "qq" && section != "qr") {
        return std::unexpected("only qq.* and qr.* keys can be set with 'config set' (use 'endpoint' for onebot endpoints)");
    }
    if (!doc.contains(section)) doc[section] = Json::object();
    if (!doc[section].is_object()) return std::unexpected("section '" + section + "' is not an object");
    auto& target = doc[section];

    if (section == "qq") {
        if (field == "platform") {
            if (!isValidPlatform(value)) {
                return std::unexpected("qq.platform must be one of: linux-latest, windows-latest, linux, windows, macos");
            }
            target[field] = value;
        } else if (field == "device_name" || field == "keystore" || field == "flash_save_dir" || field == "msf_host") {
            target[field] = value;
        } else if (field == "guid") {
            if (value == "random") {
                auto dev = DeviceIdentity::generateRandom(target.value("device_name", std::string("DeepSuki-QQNT")));
                if (!dev) return std::unexpected("failed to generate random GUID");
                target[field] = toHex(dev->guid);
            } else if (!parseGuidHex(value)) {
                return std::unexpected("qq.guid must be 32 hexadecimal characters or 'random'");
            } else {
                target[field] = value;
            }
        } else if (field == "auto_login" || field == "suki_command" || field == "auto_save_flash") {
            auto b = parseBoolText(value);
            if (!b) return std::unexpected(b.error());
            target[field] = *b;
        } else if (field == "sign_url") {
            if (!isValidSignUrl(value)) {
                return std::unexpected("qq.sign_url must be an HTTP(S) URL without query credentials (or empty)");
            }
            target[field] = value;
        } else if (field == "sign_api_key") {
            if (!isValidSignApiKey(value)) {
                return std::unexpected("qq.sign_api_key must contain printable ASCII without spaces");
            }
            target[field] = value;
        } else if (field == "msf_port") {
            auto v = parseIntRange(value, 1, 65535);
            if (!v) return std::unexpected(v.error());
            target[field] = static_cast<std::uint16_t>(*v);
        } else if (field == "proxy") {
            if (!value.empty()) {
                std::string host;
                std::uint16_t port = 0;
                if (!parseHostPort(value, host, port)) {
                    return std::unexpected("qq.proxy must be HOST:PORT or empty");
                }
            }
            target[field] = value;
        } else if (field == "qr_lifetime_seconds") {
            auto v = parseIntRange(value, 15, 600);
            if (!v) return std::unexpected(v.error());
            target[field] = static_cast<int>(*v);
        } else if (field == "qr_poll_interval_seconds") {
            auto v = parseIntRange(value, 1, 60);
            if (!v) return std::unexpected(v.error());
            target[field] = static_cast<int>(*v);
        } else if (field == "heartbeat_seconds") {
            auto v = parseIntRange(value, 0, 3600);
            if (!v) return std::unexpected(v.error());
            target[field] = static_cast<int>(*v);
        } else {
            return std::unexpected("unknown qq setting: " + field);
        }
        return {};
    }

    if (field == "file") {
        target[field] = value;
    } else if (field == "keep_file" || field == "auto_refresh") {
        auto b = parseBoolText(value);
        if (!b) return std::unexpected(b.error());
        target[field] = *b;
    } else if (field == "style") {
        if (value != "color" && value != "plain" && value != "ascii") {
            return std::unexpected("qr.style must be one of: color, plain, ascii");
        }
        target[field] = value;
    } else if (field == "max_refresh") {
        auto v = parseIntRange(value, 0, 100);
        if (!v) return std::unexpected(v.error());
        target[field] = static_cast<int>(*v);
    } else {
        return std::unexpected("unknown qr setting: " + field);
    }
    return {};
}

} // namespace

int cmdConfigInit(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"), p.positional(0));
    if (std::filesystem::exists(path) && !p.is_flag_set("force")) {
        logging::console().error("config", "file already exists: " + path + " (pass --force to overwrite)");
        return 1;
    }
    ServerCliOptions opt;
    opt.initConfigPath = path;
    if (auto platform = p.value("platform")) {
        opt.platformName = *platform;
    }
    if (auto device = p.value("device-name")) {
        opt.deviceName = *device;
    }
    if (auto signUrl = p.value("sign-url")) {
        if (!isValidSignUrl(*signUrl)) {
            logging::console().error("config", "--sign-url must be an HTTP(S) URL without query credentials");
            return 2;
        }
        opt.signUrl = *signUrl;
    }
    if (auto guid = p.value("guid")) {
        if (!parseGuidHex(*guid)) {
            logging::console().error("config", "--guid must be 32 hexadecimal characters");
            return 2;
        }
        opt.guidHex = *guid;
    } else if (auto dev = DeviceIdentity::generateRandom(opt.deviceName)) {
        opt.guidHex = toHex(dev->guid);
    }
    if (auto written = writeConfigDocAtomic(path, buildConfigJson(opt)); !written) {
        logging::console().error("config", written.error());
        return 1;
    }
    logging::console().success("config", "wrote template configuration to: " + path);
    return 0;
}

int cmdConfigCheck(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"), p.positional(0));
    ServerCliOptions opt;
    opt.configPath = path;
    std::string err;
    if (!applyConfigJson(path, opt, err)) {
        logging::console().error("config", err);
        return 2;
    }
    if (opt.configuredEndpoints) {
        auto doc = loadConfigDoc(path);
        if (!doc) { logging::console().error("config", doc.error()); return 2; }
        if (auto ok = validateEndpointsDoc((*doc)["onebot"]); !ok) {
            logging::console().error("config", ok.error());
            return 2;
        }
    }
    if (!isValidSignApiKey(opt.signApiKey)) {
        logging::console().error("config", "invalid signing API key");
        return 2;
    }
    if (!opt.guidHex.empty() && !parseGuidHex(opt.guidHex)) {
        logging::console().error("config", "qq.guid must be 32 hexadecimal characters");
        return 2;
    }
    if (!isValidPlatform(opt.platformName)) {
        logging::console().error("config", "invalid qq.platform value");
        return 2;
    }
    logging::console().success("config", "valid; OneBot endpoints: " + std::to_string(opt.endpoints.size()));
    return 0;
}

int cmdConfigShow(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) {
        logging::console().error("config", doc.error());
        return 1;
    }
    const Json redacted = redactConfigForDisplay(*doc);
    if (p.is_flag_set("json")) {
        std::cout << redacted.dump(2) << '\n';
        return 0;
    }
    std::cout << "Config: " << path << '\n';
    if (redacted.contains("qq") && redacted["qq"].is_object()) {
        std::cout << "\n[qq]\n";
        for (const auto& item : redacted["qq"].items()) {
            const auto& v = item.value();
            std::cout << "  " << item.key() << " = " << (v.is_string() ? v.get<std::string>() : v.dump()) << '\n';
        }
    }
    if (redacted.contains("qr") && redacted["qr"].is_object()) {
        std::cout << "\n[qr]\n";
        for (const auto& item : redacted["qr"].items()) {
            const auto& v = item.value();
            std::cout << "  " << item.key() << " = " << (v.is_string() ? v.get<std::string>() : v.dump()) << '\n';
        }
    }
    if (redacted.contains("onebot") && redacted["onebot"].is_object() &&
        redacted["onebot"].contains("endpoints") && redacted["onebot"]["endpoints"].is_array()) {
        std::cout << "\n[onebot.endpoints] (" << redacted["onebot"]["endpoints"].size() << ")\n";
        for (const auto& ep : redacted["onebot"]["endpoints"]) {
            const bool enabled = ep.value("enabled", true);
            const std::string name = ep.value("name", "<unnamed>");
            const std::string type = ep.value("type", "?");
            std::cout << "  - " << name << " (" << type << ", " << (enabled ? "enabled" : "disabled") << ")\n";
        }
    }
    return 0;
}

int cmdConfigGet(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) {
        logging::console().error("config", doc.error());
        return 1;
    }
    const Json redacted = redactConfigForDisplay(*doc);
    const std::string key = p.positional(0);
    if (key == "onebot.endpoints") {
        if (!redacted.contains("onebot") || !redacted["onebot"].contains("endpoints")) {
            logging::console().error("config", "key not set: " + key);
            return 1;
        }
        std::cout << redacted["onebot"]["endpoints"].dump(2) << '\n';
        return 0;
    }
    std::string section, field;
    if (auto ok = splitKey(key, section, field); !ok) {
        logging::console().error("config", ok.error());
        return 2;
    }
    if (!redacted.contains(section) || !redacted[section].is_object()) {
        logging::console().error("config", "section not found: " + section);
        return 1;
    }
    const auto& obj = redacted[section];
    const std::string setField = field + "_set";
    if (field == "sign_api_key" && obj.contains(setField)) {
        std::cout << (obj[setField].get<bool>() ? "<set>" : "<empty>") << '\n';
        return 0;
    }
    if (!obj.contains(field)) {
        logging::console().error("config", "key not set: " + key);
        return 1;
    }
    const auto& val = obj[field];
    std::cout << (val.is_string() ? val.get<std::string>() : val.dump()) << '\n';
    return 0;
}

int cmdConfigSet(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) {
        logging::console().error("config", doc.error());
        return 1;
    }
    const std::string key = p.positional(0);
    const std::string value = p.positional(1);
    if (auto ok = setConfigField(*doc, key, value); !ok) {
        logging::console().error("config", ok.error());
        return 2;
    }
    if (auto written = writeConfigDocAtomic(path, *doc); !written) {
        logging::console().error("config", written.error());
        return 1;
    }
    if (key == "qq.sign_api_key") {
        logging::console().success("config", value.empty() ? "cleared qq.sign_api_key" : "updated qq.sign_api_key");
    } else if (key == "qq.guid" && value == "random") {
        logging::console().success("config", "updated qq.guid = " + (*doc)["qq"]["guid"].get<std::string>());
    } else {
        logging::console().success("config", "updated " + key);
    }
    return 0;
}

int cmdConfigUnset(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) {
        logging::console().error("config", doc.error());
        return 1;
    }
    const std::string key = p.positional(0);
    std::string section, field;
    if (auto ok = splitKey(key, section, field); !ok) {
        logging::console().error("config", ok.error());
        return 2;
    }
    if (section != "qq" && section != "qr") {
        logging::console().error("config", "only qq.* and qr.* keys can be unset");
        return 2;
    }
    if (doc->contains(section) && (*doc)[section].is_object()) {
        (*doc)[section].erase(field);
    }
    if (auto written = writeConfigDocAtomic(path, *doc); !written) {
        logging::console().error("config", written.error());
        return 1;
    }
    logging::console().success("config", "unset " + key);
    return 0;
}

} // namespace deepsuki::qqnt::cli::onebot
