#include "arguments.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <string_view>

namespace deepsuki::qqnt::cli::probe {

void printUsage() {
    std::cout
        << "usage: qqnt_probe [options]\n"
        << "  --host H             MSF host (default msfwifi.3g.qq.com)\n"
        << "  --port P             MSF port (default 8080)\n"
        << "  --proxy HOST:PORT    HTTP CONNECT proxy (default 127.0.0.1:17897)\n"
        << "  --direct             connect without a proxy\n"
        << "  --uin U              placeholder uin (default 0)\n"
        << "  --seq N              int32 sequence seed\n"
        << "  --qr-cmd CMD         QR command (default wtlogin.trans_emp)\n"
        << "  --sign-url URL       qsign endpoint (default http://127.0.0.1:18080/sign)\n"
        << "  --heartbeat-only     skip the QR login request\n"
        << "  --qr-only            skip heartbeat\n"
        << "  --observe-poll       run experimental QR status polling\n"
        << "  --poll-count N       number of status polls (default 1, maximum 20)\n"
        << "  --poll-interval N    seconds between polls (default 2)\n"
        << "  --dry-run            build and self-inspect frames, no network\n"
        << "  --wait N             response wait seconds (default 8)\n"
        << "  --sign-wait N        qsign wait seconds (default 120)\n";
}

bool parseArgs(int argc, char** argv, Args& args) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        auto next = [&](std::string& out) -> bool {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << arg << "\n";
                return false;
            }
            out = argv[++i];
            return true;
        };
        if (arg == "--host") {
            if (!next(args.host)) return false;
        } else if (arg == "--port") {
            std::string v;
            if (!next(v)) return false;
            args.port = static_cast<std::uint16_t>(std::stoi(v));
        } else if (arg == "--proxy") {
            std::string v;
            if (!next(v)) return false;
            const auto colon = v.rfind(':');
            if (colon == std::string::npos) {
                std::cerr << "proxy must be HOST:PORT\n";
                return false;
            }
            args.proxyHost = v.substr(0, colon);
            args.proxyPort = static_cast<std::uint16_t>(std::stoi(v.substr(colon + 1)));
        } else if (arg == "--direct") {
            args.direct = true;
        } else if (arg == "--uin") {
            if (!next(args.uin)) return false;
        } else if (arg == "--seq") {
            std::string v;
            if (!next(v)) return false;
            args.seq = std::stoi(v);
        } else if (arg == "--qr-cmd") {
            if (!next(args.qrCommand)) return false;
        } else if (arg == "--sign-url") {
            if (!next(args.signUrl)) return false;
        } else if (arg == "--heartbeat-only") {
            args.qr = false;
        } else if (arg == "--qr-only") {
            args.heartbeat = false;
        } else if (arg == "--observe-poll") {
            args.observePoll = true;
        } else if (arg == "--poll-count") {
            std::string v;
            if (!next(v)) return false;
            args.pollCount = std::stoi(v);
        } else if (arg == "--poll-interval") {
            std::string v;
            if (!next(v)) return false;
            args.pollIntervalSeconds = std::stoi(v);
        } else if (arg == "--dry-run") {
            args.dryRun = true;
        } else if (arg == "--wait") {
            std::string v;
            if (!next(v)) return false;
            args.waitSeconds = std::stoi(v);
        } else if (arg == "--sign-wait") {
            std::string v;
            if (!next(v)) return false;
            args.signWaitSeconds = std::stoi(v);
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            std::exit(0);
        } else {
            std::cerr << "unknown argument: " << arg << "\n";
            return false;
        }
    }
    if (args.observePoll && !args.qr) {
        std::cerr << "--observe-poll requires a QR request\n";
        return false;
    }
    if (args.pollCount < 1 || args.pollCount > 20 || args.pollIntervalSeconds < 1 ||
        args.pollIntervalSeconds > 60 || args.waitSeconds < 1 || args.waitSeconds > 120 ||
        args.signWaitSeconds < 1 || args.signWaitSeconds > 300) {
        std::cerr << "invalid poll count, interval, or timeout\n";
        return false;
    }
    return true;
}

bool initializeSequence(Args& args) {
    if (args.seq == 0) {
        std::random_device rd;
        args.seq = static_cast<std::int32_t>(rd() %
            (static_cast<unsigned int>(std::numeric_limits<std::int32_t>::max()) -
             static_cast<unsigned int>(2 + args.pollCount))) + 1;
    }
    if (args.seq > std::numeric_limits<std::int32_t>::max() - 2 - args.pollCount) {
        std::cerr << "sequence seed is too large\n";
        return false;
    }
    return true;
}

} // namespace deepsuki::qqnt::cli::probe
