#pragma once

#include "deepsuki/qqnt/highway/uploader.hpp"

#include <chrono>

namespace deepsuki::qqnt::highway::detail {

// Bound quiet connections AND trickle responses. Each frame gets at most
// its own budget, never more than the time left in the whole exchange.
struct UploadBudget {
    std::chrono::milliseconds frame{std::chrono::seconds(60)};
    std::chrono::milliseconds total{std::chrono::minutes(15)};
};

void uploadWithBudget(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::vector<std::vector<std::uint8_t>> frames,
    std::function<void(std::expected<void, std::string>)> callback,
    UploadBudget budget);

} // namespace deepsuki::qqnt::highway::detail
