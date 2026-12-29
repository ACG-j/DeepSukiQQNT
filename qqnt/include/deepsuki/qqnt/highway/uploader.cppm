module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <vector>

export module deepsuki.qqnt.highway.uploader;
import deepsuki.qqnt.net.http;

export namespace deepsuki::qqnt::highway {

// Posts Highway frames generated on demand to one HTTP endpoint, in order,
// without buffering the entire file as encoded frames in memory.
void uploadHighwayStream(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::size_t frameCount,
    std::function<std::vector<std::uint8_t>(std::size_t index)> frameProvider,
    std::function<void(std::expected<void, std::string>)> callback,
    net::HttpProxy proxy = {});

// Posts prebuilt Highway frames to one HTTP endpoint, in order, without
// blocking the EventLoop. Frame bytes may contain a login signature; they are
// not written to logs and are released after each response. The caller owns
// the running loop and must keep it alive until completion.
void uploadHighwayFrames(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::vector<std::vector<std::uint8_t>> frames,
    std::function<void(std::expected<void, std::string>)> callback,
    net::HttpProxy proxy = {});

} // namespace deepsuki::qqnt::highway
