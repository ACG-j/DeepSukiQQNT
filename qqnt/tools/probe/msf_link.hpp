#pragma once

#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

import deepsuki.qqnt.msf.msf_client;

namespace deepsuki::qqnt::cli::probe {

struct Args;

// The probe thread owns this link; the MSF client's loop callbacks publish
// readiness and frames under the mutex. The running loop must outlive the link.
class MsfLink {
public:
    explicit MsfLink(trantor::EventLoop* loop);
    bool connect(const Args& args);
    std::optional<std::vector<std::uint8_t>> nextFrame(std::chrono::steady_clock::time_point deadline);
    void send(std::vector<std::uint8_t> frame);
    void stop();

private:
    bool waitReady();

    struct State {
        std::mutex mutex;
        std::condition_variable cv;
        std::deque<std::vector<std::uint8_t>> frames;
        std::size_t queuedBytes{0};
        bool ready{false};
        std::string readyError;
        bool failed{false};
        std::string failure;
    } state_;
    // Destroy the client (and drain its callbacks) before destroying their state.
    msf::MsfClient client_;
};

} // namespace deepsuki::qqnt::cli::probe
