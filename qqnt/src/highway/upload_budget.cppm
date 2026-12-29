module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <vector>

export module deepsuki.qqnt.highway.upload_budget;
import deepsuki.qqnt.net.http;

export namespace deepsuki::qqnt::highway::detail {

// Bound quiet connections AND trickle responses. Each frame gets at most
// its own budget, never more than the time left in the whole exchange.
struct UploadBudget {
    std::chrono::milliseconds frame{std::chrono::seconds(60)};
    std::chrono::milliseconds total{std::chrono::minutes(15)};
    std::size_t maxChunkRetries{0};
};

using FrameProvider = std::function<std::vector<std::uint8_t>(std::size_t index)>;

void uploadWithBudget(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::size_t frameCount,
    FrameProvider frameProvider,
    std::function<void(std::expected<void, std::string>)> callback,
    UploadBudget budget,
    net::HttpProxy proxy = {});

void uploadWithBudget(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::vector<std::vector<std::uint8_t>> frames,
    std::function<void(std::expected<void, std::string>)> callback,
    UploadBudget budget,
    net::HttpProxy proxy = {});

} // namespace deepsuki::qqnt::highway::detail
