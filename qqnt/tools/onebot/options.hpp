#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>
#include <nlohmann/json.hpp>

import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.platform.profile;

namespace deepsuki::qqnt::cli::onebot {

struct ServerCliOptions {
    onebot11::OneBot11Config ob11;
    std::vector<onebot11::EndpointConfig> endpoints;
    bool configuredEndpoints{false};
    bool checkConfig{false};

    std::string platformName{"linux-latest"};
    std::string deviceName{"DeepSuki-QQNT"};
    std::string guidHex;
    std::string signUrl{std::string(platform::kDefaultQSignUrl)};
    bool signUrlFromCli{false};
    std::string signApiKey;
    std::string msfHost{std::string(platform::kMsfHost)};
    std::uint16_t msfPort{platform::kMsfPort};
    std::string proxyHost;
    std::uint16_t proxyPort{0};
    int qrLifetimeSeconds{120};
    int pollIntervalSeconds{2};
    int ssoHeartbeatSeconds{270};

    std::string keystorePath;
    bool autoLogin{true};
    bool deferLogin{false};
    bool sukiCommand{true};
    bool sukiCommandExplicit{false};
    bool sukiCommandForcedOff{false};
    bool autoSaveFlash{true};
    bool autoSaveFlashExplicit{false};
    std::string flashSaveDir;
    std::string qrFile{"qrcode.png"};
    bool keepQr{false};
    bool qrAscii{false};
    bool qrNoColor{false};
    bool qrColorExplicit{false};
    bool qrStyleExplicit{false};
    bool autoRefresh{true};
    int maxRefresh{5};

    std::string mgmtHost;
    std::uint16_t mgmtPort{0};
    std::string mgmtToken;

    std::string configPath;
    std::string initConfigPath;
};

} // namespace deepsuki::qqnt::cli::onebot
