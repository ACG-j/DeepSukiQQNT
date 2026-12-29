module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

module deepsuki.qqnt.highway.uploader;
import std;
import deepsuki.qqnt.highway.upload_budget;
import deepsuki.qqnt.net.http;

namespace deepsuki::qqnt::highway {

void uploadHighwayStream(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::size_t frameCount,
    std::function<std::vector<std::uint8_t>(std::size_t index)> frameProvider,
    std::function<void(std::expected<void, std::string>)> callback,
    net::HttpProxy proxy) {
    detail::UploadBudget budget;
    budget.maxChunkRetries = 2;
    detail::uploadWithBudget(
        loop, endpoint, frameCount, std::move(frameProvider), std::move(callback), budget, std::move(proxy));
}

void uploadHighwayFrames(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::vector<std::vector<std::uint8_t>> frames,
    std::function<void(std::expected<void, std::string>)> callback,
    net::HttpProxy proxy) {
    detail::UploadBudget budget;
    budget.maxChunkRetries = 2;
    detail::uploadWithBudget(loop, endpoint, std::move(frames), std::move(callback), budget, std::move(proxy));
}

} // namespace deepsuki::qqnt::highway
