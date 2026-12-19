module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

module deepsuki.qqnt.highway.uploader;
import std;
import deepsuki.qqnt.highway.upload_budget;
import deepsuki.qqnt.net.http;

namespace deepsuki::qqnt::highway {

void uploadHighwayFrames(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::vector<std::vector<std::uint8_t>> frames,
    std::function<void(std::expected<void, std::string>)> callback) {
    detail::uploadWithBudget(loop, endpoint, std::move(frames), std::move(callback), {});
}

} // namespace deepsuki::qqnt::highway
