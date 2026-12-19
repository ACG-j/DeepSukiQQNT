#pragma once

#include "deepsuki/qqnt/platform/profile.hpp"

#include <cstdint>
#include <string>

namespace deepsuki::qqnt::cli::probe {

struct Args {
    std::string host{std::string(platform::kMsfHost)};
    std::uint16_t port{platform::kMsfPort};
    std::string proxyHost{"127.0.0.1"};
    std::uint16_t proxyPort{17897};
    bool direct{false};
    std::string uin{"0"};
    std::int32_t seq{0};
    std::string qrCommand{"wtlogin.trans_emp"};
    std::string signUrl{std::string(platform::kDefaultQSignUrl)};
    bool heartbeat{true};
    bool qr{true};
    bool observePoll{false};
    int pollCount{1};
    int pollIntervalSeconds{2};
    bool dryRun{false};
    int waitSeconds{8};
    int signWaitSeconds{120};
};

void printUsage();
bool parseArgs(int argc, char** argv, Args& args);
bool initializeSequence(Args& args);

} // namespace deepsuki::qqnt::cli::probe
