#pragma once

#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

#include <condition_variable>
#include <cstdint>
#include <expected>
#include <mutex>
#include <optional>
#include <span>
#include <string>

import deepsuki.qqnt.sign.qsign_client;

namespace deepsuki::qqnt::cli::probe {

struct Args;

// One signing request at a time on the probe thread. Client destruction drains
// callbacks (including timeout/early-return paths) before state is destroyed.
class SigningClient {
public:
    explicit SigningClient(trantor::EventLoop* loop) : client_(loop) {}
    std::optional<sign::QSignResult> signPacket(const Args& args, std::int32_t sequence,
                                              std::span<const std::uint8_t> packet);

private:
    struct State {
        std::mutex mutex;
        std::condition_variable cv;
        bool signDone{false};
        std::optional<sign::QSignResult> signedResult;
        std::string signError;
    } state_;
    sign::QSignClient client_;
};

} // namespace deepsuki::qqnt::cli::probe
