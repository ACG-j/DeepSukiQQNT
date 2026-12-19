module;
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <vector>

export module deepsuki.qqnt.sign.qsign_types;

export namespace deepsuki::qqnt::sign {

struct SecurityChannelRequest {
    std::uint64_t id{0};
    std::string command;
    std::vector<std::uint8_t> payload;
};

struct SecurityChannelBatch {
    bool supported{false};
    std::vector<SecurityChannelRequest> requests;
};

struct QSignResult {
    std::vector<std::uint8_t> sign;
    std::vector<std::uint8_t> token;
    std::vector<std::uint8_t> extra;
    std::vector<SecurityChannelRequest> channelRequests;
};

using QSignCallback = std::function<void(std::expected<QSignResult, std::string>)>;
using SecurityChannelCallback = std::function<void(std::expected<SecurityChannelBatch, std::string>)>;
using SignRequestId = std::uint64_t;

} // namespace deepsuki::qqnt::sign
