#include "device_commands.hpp"
#include "config_store.hpp"
#include "option_values.hpp"

#include <filesystem>
#include <iostream>

import deepsuki.qqnt.device_identity;
import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.session.keystore_file;
import mcpplibs.cmdline;

namespace deepsuki::qqnt::cli::onebot {

using mcpplibs::cmdline::ParsedArgs;

int cmdDeviceShow(const ParsedArgs& p) {
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) { logging::console().error("device", doc.error()); return 1; }
    const Json qq = doc->value("qq", Json::object());
    const Json info{
        {"platform", qq.value("platform", std::string("linux-latest"))},
        {"device_name", qq.value("device_name", std::string("DeepSuki-QQNT"))},
        {"guid", qq.value("guid", std::string{})},
        {"keystore", qq.value("keystore", std::string("keystore.json"))},
    };
    if (p.is_flag_set("json")) {
        std::cout << info.dump(2) << '\n';
        return 0;
    }
    std::cout << "platform:    " << info["platform"].get<std::string>() << '\n'
              << "device_name: " << info["device_name"].get<std::string>() << '\n'
              << "guid:        " << info["guid"].get<std::string>() << '\n'
              << "keystore:    " << info["keystore"].get<std::string>() << '\n';
    return 0;
}

int cmdDeviceRegenGuid(const ParsedArgs& p) {
    if (!p.is_flag_set("yes")) {
        logging::console().error("device", "refusing to regenerate GUID without --yes (this changes device identity)");
        return 2;
    }
    const std::string path = resolveConfigPath(p.value("config"));
    auto doc = loadConfigDoc(path);
    if (!doc) { logging::console().error("device", doc.error()); return 1; }
    if (!doc->contains("qq") || !(*doc)["qq"].is_object()) (*doc)["qq"] = Json::object();
    const auto name = (*doc)["qq"].value("device_name", std::string("DeepSuki-QQNT"));
    auto dev = DeviceIdentity::generateRandom(name);
    if (!dev) {
        logging::console().error("device", "failed to generate random GUID");
        return 1;
    }
    const auto guid = toHex(dev->guid);
    (*doc)["qq"]["guid"] = guid;
    if (auto written = writeConfigDocAtomic(path, *doc); !written) {
        logging::console().error("device", written.error());
        return 1;
    }
    logging::console().success("device", "regenerated qq.guid = " + guid);
    return 0;
}

int cmdKeystoreStatus(const ParsedArgs& p) {
    const std::string path = resolveKeystorePath(p.value("config"), p.value("path").value_or(std::string{}));
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (!exists) {
        if (p.is_flag_set("json")) {
            std::cout << Json{{"path", path}, {"exists", false}}.dump(2) << '\n';
        } else {
            std::cout << "keystore: " << path << " (not found)\n";
        }
        return 0;
    }
    auto loaded = session::loadKeystoreFile(path);
    if (!loaded) {
        logging::console().error("keystore", "failed to read " + path + ": " + loaded.error());
        return 1;
    }
    const Json info{
        {"path", path},
        {"exists", true},
        {"uin", loaded->uin},
        {"uid", loaded->uid},
        {"device_name", loaded->deviceName},
        {"guid", toHex(loaded->guid)},
        {"can_fast_login", loaded->canFastLogin()},
    };
    if (p.is_flag_set("json")) {
        std::cout << info.dump(2) << '\n';
        return 0;
    }
    std::cout << "path:           " << path << '\n'
              << "uin:            " << loaded->uin << '\n'
              << "uid:            " << loaded->uid << '\n'
              << "device_name:    " << loaded->deviceName << '\n'
              << "guid:           " << toHex(loaded->guid) << '\n'
              << "can_fast_login: " << (loaded->canFastLogin() ? "yes" : "no") << '\n';
    return 0;
}

int cmdKeystoreClear(const ParsedArgs& p) {
    if (!p.is_flag_set("yes")) {
        logging::console().error("keystore", "refusing to delete keystore without --yes");
        return 2;
    }
    const std::string path = resolveKeystorePath(p.value("config"), p.value("path").value_or(std::string{}));
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        logging::console().info("keystore", "no keystore file at: " + path);
        return 0;
    }
    if (!std::filesystem::remove(path, ec) || ec) {
        logging::console().error("keystore", "failed to delete keystore: " + path);
        return 1;
    }
    logging::console().success("keystore", "removed keystore: " + path);
    return 0;
}

} // namespace deepsuki::qqnt::cli::onebot
