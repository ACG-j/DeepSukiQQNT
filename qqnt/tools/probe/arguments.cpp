#include "arguments.hpp"
#include "run_probe.hpp"

#include <charconv>
#include <iostream>
#include <limits>
#include <random>
#include <string_view>

import deepsuki.qqnt.cli.probe_tree;
import mcpplibs.cmdline;

namespace deepsuki::qqnt::cli::probe {

namespace {

using mcpplibs::cmdline::ParsedArgs;

bool parseProxy(std::string_view text, std::string& host, std::uint16_t& port) {
    const auto colon = text.rfind(':');
    if (colon == std::string_view::npos || colon == 0 || colon + 1 >= text.size()) {
        return false;
    }
    unsigned int p = 0;
    const auto portStr = text.substr(colon + 1);
    const auto [end, ec] = std::from_chars(portStr.data(), portStr.data() + portStr.size(), p);
    if (ec != std::errc{} || end != portStr.data() + portStr.size() || p == 0 || p > 65535) {
        return false;
    }
    host = std::string(text.substr(0, colon));
    port = static_cast<std::uint16_t>(p);
    return true;
}

int executeProbe(const ParsedArgs& p) {
    Args args;
    if (auto v = p.value("host")) args.host = *v;
    if (auto v = p.value_as<std::uint16_t>("port")) args.port = *v;
    if (auto v = p.value("proxy")) {
        if (!parseProxy(*v, args.proxyHost, args.proxyPort)) {
            std::cerr << "proxy must be HOST:PORT\n";
            return 2;
        }
    }
    if (p.is_flag_set("direct")) args.direct = true;
    if (auto v = p.value("uin")) args.uin = *v;
    if (auto v = p.value_as<std::int32_t>("seq")) args.seq = *v;
    if (auto v = p.value("qr-cmd")) args.qrCommand = *v;
    if (auto v = p.value("sign-url")) args.signUrl = *v;
    if (p.is_flag_set("heartbeat-only")) args.qr = false;
    if (p.is_flag_set("qr-only")) args.heartbeat = false;
    if (p.is_flag_set("observe-poll")) args.observePoll = true;
    if (auto v = p.value_as<int>("poll-count")) args.pollCount = *v;
    if (auto v = p.value_as<int>("poll-interval")) args.pollIntervalSeconds = *v;
    if (p.is_flag_set("dry-run")) args.dryRun = true;
    if (auto v = p.value_as<int>("wait")) args.waitSeconds = *v;
    if (auto v = p.value_as<int>("sign-wait")) args.signWaitSeconds = *v;

    if (args.observePoll && !args.qr) {
        std::cerr << "--observe-poll requires a QR request\n";
        return 2;
    }
    if (args.pollCount < 1 || args.pollCount > 20 || args.pollIntervalSeconds < 1 ||
        args.pollIntervalSeconds > 60 || args.waitSeconds < 1 || args.waitSeconds > 120 ||
        args.signWaitSeconds < 1 || args.signWaitSeconds > 300) {
        std::cerr << "invalid poll count, interval, or timeout\n";
        return 2;
    }
    if (!initializeSequence(args)) return 2;
    return runProbe(args);
}

} // namespace

int runCli(int argc, char** argv) {
    return buildProbeCli(executeProbe).run(argc, argv);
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
