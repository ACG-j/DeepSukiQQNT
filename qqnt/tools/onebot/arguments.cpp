#include "arguments.hpp"
#include "options.hpp"
#include "option_values.hpp"
#include "config_file.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include "deepsuki/qqnt/logging/console_logger.hpp"

namespace deepsuki::qqnt::cli::onebot {

namespace {

void printUsage() {
    std::cout
        << "usage: qqnt_onebot [options]\n"
        << "\nOneBot 11 options:\n"
        << "  --config PATH              load JSON configuration file\n"
        << "  --init-config PATH         write template JSON config (with random GUID) and exit\n"
        << "  --check-config             validate configuration and exit\n"
        << "  --host IP                  OneBot 11 listen address (default 127.0.0.1)\n"
        << "  --http-port PORT           OneBot 11 HTTP API port (default 5700)\n"
        << "  --ws-port PORT             OneBot 11 Forward WebSocket port (default 6700)\n"
        << "  --share-port               serve HTTP API and Forward WebSocket on --http-port\n"
        << "  --no-http                  disable OneBot 11 HTTP API listener\n"
        << "  --no-ws                    disable OneBot 11 Forward WebSocket listener\n"
        << "  --token TOKEN              OneBot 11 access_token\n"
        << "  --post-format FMT          message format: array | cq (default array)\n"
        << "  --reverse-ws URL           add Reverse WebSocket URL (repeatable)\n"
        << "  --webhook URL              add HTTP Webhook POST URL (repeatable)\n"
        << "  --webhook-secret SECRET    HMAC-SHA1 secret for HTTP Webhooks\n"
        << "  --heartbeat-ms N           OneBot heartbeat interval ms (default 30000)\n"
        << "  --no-heartbeat             disable OneBot meta heartbeat events\n"
        << "\nQQ & QR login options:\n"
        << "  --sign-url URL             qsign URL (default http://127.0.0.1:18080/sign)\n"
        << "                             API key: DEEPSUKI_QSIGN_API_TOKEN or qq.sign_api_key\n"
        << "  --msf-host HOST            QQ MSF host (default msfwifi.3g.qq.com)\n"
        << "  --msf-port PORT            QQ MSF port (default 8080)\n"
        << "  --proxy HOST:PORT          optional HTTP CONNECT proxy (default direct)\n"
        << "  --platform P               linux-latest | windows-latest | linux | windows | macos (default linux-latest)\n"
        << "  --device-name NAME         virtual device name (default DeepSuki-QQNT)\n"
        << "  --guid 32_HEX              fixed 16-byte device GUID in hex\n"
        << "  --keystore PATH            login ticket file (default keystore.json beside --config)\n"
        << "  --no-auto-login            ignore a saved keystore and always show a QR code\n"
        << "  --defer-login              wait for a management request before starting QR login\n"
        << "  --no-suki-command          disable the built-in #suki status command\n"
        << "  --qr-file PATH             output QR PNG path (default qrcode.png)\n"
        << "  --keep-qr                  do not delete QR PNG after login finishes\n"
        << "  --qr-ascii                 render terminal QR with 7-bit ASCII (#^.)\n"
        << "  --qr-no-color              render Unicode half-blocks without ANSI colors\n"
        << "  --qr-color                 force ANSI high-contrast terminal QR colors\n"
        << "  --no-auto-refresh          stop instead of refreshing when QR expires\n"
        << "  --max-refresh N            max automatic QR refreshes on expiry (default 5)\n";
}

} // namespace

bool parseArgs(int argc, char** argv, ServerCliOptions& opt) {
    // First pass: load --config or handle --init-config / --help before CLI overrides.
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage();
            std::exit(0);
        }
        if (arg == "--config" && i + 1 < argc) {
            opt.configPath = argv[++i];
        } else if (arg == "--init-config" && i + 1 < argc) {
            opt.initConfigPath = argv[++i];
        }
    }

    if (!opt.configPath.empty()) {
        std::string err;
        if (!applyConfigJson(opt.configPath, opt, err)) {
            logging::console().error("config", err);
            return false;
        }
    }

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (opt.configuredEndpoints && (arg == "--host" || arg == "--http-port" || arg == "--ws-port" ||
            arg == "--share-port" || arg == "--no-http" || arg == "--no-ws" || arg == "--token" ||
            arg == "--post-format" || arg == "--reverse-ws" || arg == "--webhook" ||
            arg == "--webhook-secret" || arg == "--heartbeat-ms" || arg == "--no-heartbeat")) {
            logging::console().error("config", "configure OneBot endpoints in the JSON file, not with CLI endpoint flags");
            return false;
        }
        auto next = [&](std::string& out) -> bool {
            if (i + 1 >= argc) {
                logging::console().error("config", "missing value for " + std::string(arg));
                return false;
            }
            out = argv[++i];
            return true;
        };

        if (arg == "--check-config") {
            opt.checkConfig = true;
        } else if (arg == "--config" || arg == "--init-config") {
            std::string dummy;
            if (!next(dummy)) return false;
        } else if (arg == "--host") {
            if (!next(opt.ob11.host)) return false;
        } else if (arg == "--http-port") {
            std::string v;
            if (!next(v)) return false;
            opt.ob11.httpPort = static_cast<std::uint16_t>(std::stoul(v));
        } else if (arg == "--ws-port") {
            std::string v;
            if (!next(v)) return false;
            opt.ob11.wsPort = static_cast<std::uint16_t>(std::stoul(v));
        } else if (arg == "--share-port") {
            opt.ob11.sharePort = true;
        } else if (arg == "--no-http") {
            opt.ob11.enableHttp = false;
        } else if (arg == "--no-ws") {
            opt.ob11.enableWs = false;
        } else if (arg == "--token") {
            if (!next(opt.ob11.accessToken)) return false;
        } else if (arg == "--post-format") {
            if (!next(opt.ob11.postFormat)) return false;
            if (opt.ob11.postFormat == "cq") opt.ob11.postFormat = "string";
            if (opt.ob11.postFormat != "array" && opt.ob11.postFormat != "string") {
                logging::console().error("config", "--post-format must be 'array' or 'string'");
                return false;
            }
        } else if (arg == "--reverse-ws") {
            std::string u;
            if (!next(u)) return false;
            opt.ob11.reverseWsUrls.push_back(std::move(u));
        } else if (arg == "--webhook") {
            std::string u;
            if (!next(u)) return false;
            opt.ob11.httpPostUrls.push_back(std::move(u));
        } else if (arg == "--webhook-secret") {
            if (!next(opt.ob11.webhookSecret)) return false;
        } else if (arg == "--heartbeat-ms") {
            std::string v;
            if (!next(v)) return false;
            opt.ob11.heartbeatIntervalMs = static_cast<std::uint32_t>(std::stoul(v));
        } else if (arg == "--no-heartbeat") {
            opt.ob11.enableHeartbeats = false;
        } else if (arg == "--sign-url") {
            if (!next(opt.signUrl)) return false;
            opt.signUrlFromCli = true;
        } else if (arg == "--msf-host") {
            if (!next(opt.msfHost)) return false;
        } else if (arg == "--msf-port") {
            std::string v;
            if (!next(v)) return false;
            opt.msfPort = static_cast<std::uint16_t>(std::stoul(v));
        } else if (arg == "--proxy") {
            std::string v;
            if (!next(v)) return false;
            if (!parseHostPort(v, opt.proxyHost, opt.proxyPort)) {
                logging::console().error("config", "--proxy must be HOST:PORT");
                return false;
            }
        } else if (arg == "--platform") {
            if (!next(opt.platformName)) return false;
        } else if (arg == "--device-name") {
            if (!next(opt.deviceName)) return false;
        } else if (arg == "--guid") {
            if (!next(opt.guidHex)) return false;
        } else if (arg == "--keystore") {
            if (!next(opt.keystorePath)) return false;
        } else if (arg == "--no-auto-login") {
            opt.autoLogin = false;
        } else if (arg == "--defer-login") {
            opt.deferLogin = true;
        } else if (arg == "--no-suki-command") {
            opt.sukiCommand = false;
            opt.sukiCommandForcedOff = true;
        } else if (arg == "--qr-file") {
            if (!next(opt.qrFile)) return false;
        } else if (arg == "--keep-qr") {
            opt.keepQr = true;
        } else if (arg == "--qr-ascii") {
            opt.qrAscii = true;
        } else if (arg == "--qr-no-color") {
            opt.qrNoColor = true;
        } else if (arg == "--qr-color") {
            opt.qrColorExplicit = true;
            opt.qrNoColor = false;
            opt.qrAscii = false;
        } else if (arg == "--no-auto-refresh") {
            opt.autoRefresh = false;
        } else if (arg == "--max-refresh") {
            std::string v;
            if (!next(v)) return false;
            opt.maxRefresh = std::stoi(v);
        } else {
            logging::console().error("config", "unknown argument: " + std::string(arg));
            return false;
        }
    }

    if (const char* key = std::getenv("DEEPSUKI_QSIGN_API_TOKEN"); key && *key) opt.signApiKey = key;
    if (opt.signApiKey.size() > 512 || !std::all_of(opt.signApiKey.begin(), opt.signApiKey.end(),
        [](unsigned char c) { return c >= 0x21 && c <= 0x7e; })) {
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
    if (opt.platformName != "linux-latest" && opt.platformName != "windows-latest" &&
        opt.platformName != "linux" && opt.platformName != "windows" &&
        opt.platformName != "macos") {
        logging::console().error("config", "--platform must be one of: linux-latest, windows-latest, linux, windows, macos");
        return false;
    }
    return true;
}

} // namespace deepsuki::qqnt::cli::onebot
