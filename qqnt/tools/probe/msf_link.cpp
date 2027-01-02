module deepsuki.qqnt.cli.probe;

import std;
import :msf_link;
import :arguments;
import mcpplibs.mwrap.trantor;

namespace deepsuki::qqnt::cli::probe {

MsfLink::MsfLink(trantor::EventLoop* loop) : client_(loop) {
    client_.setFrameCallback([&state = state_](std::vector<std::uint8_t> frame) {
        std::lock_guard lock(state.mutex);
        constexpr std::size_t kMaxQueuedBytes = 16 * 1024 * 1024;
        if (state.frames.size() >= 32 || frame.size() > kMaxQueuedBytes - state.queuedBytes) {
            state.failed = true;
            state.failure = "msf: receive queue limit exceeded";
            state.cv.notify_all();
            return;
        }
        state.queuedBytes += frame.size();
        state.frames.push_back(std::move(frame));
        state.cv.notify_all();
    });
    client_.setErrorCallback([&state = state_](std::string error) {
        std::lock_guard lock(state.mutex);
        state.failed = true;
        state.failure = std::move(error);
        state.cv.notify_all();
    });
}

bool MsfLink::waitReady() {
    std::unique_lock lock(state_.mutex);
    if (!state_.cv.wait_for(lock, std::chrono::seconds(10),
                             [&] { return state_.ready || state_.failed; })) {
        std::cout << "[probe] connect timeout\n";
        return false;
    }
    if (state_.failed && !state_.ready) {
        std::cout << "[probe] connect failed: " << state_.failure << "\n";
        return false;
    }
    if (!state_.readyError.empty()) {
        std::cout << "[probe] connect failed: " << state_.readyError << "\n";
        return false;
    }
    return state_.ready;
}

std::optional<std::vector<std::uint8_t>> MsfLink::nextFrame(
    std::chrono::steady_clock::time_point deadline) {
    std::unique_lock lock(state_.mutex);
    if (!state_.cv.wait_until(lock, deadline, [&] {
            return !state_.frames.empty() || state_.failed;
        })) {
        return std::nullopt;
    }
    if (state_.frames.empty()) {
        return std::nullopt;
    }
    auto frame = std::move(state_.frames.front());
    state_.frames.pop_front();
    state_.queuedBytes -= frame.size();
    return frame;
}

bool MsfLink::connect(const Args& args) {
    std::cout << "[probe] connecting to " << args.host << ":" << args.port;
    if (args.direct) {
        std::cout << " (direct)\n";
    } else {
        std::cout << " via proxy " << args.proxyHost << ":" << args.proxyPort << "\n";
    }

    msf::MsfOptions options;
    options.host = args.host;
    options.port = args.port;
    if (!args.direct) {
        options.proxyHost = args.proxyHost;
        options.proxyPort = args.proxyPort;
    }
    client_.start(options, [&state = state_](std::string error) {
        std::lock_guard lock(state.mutex);
        state.ready = true;
        state.readyError = std::move(error);
        state.cv.notify_all();
    });
    if (!waitReady()) {
        return false;
    }
    std::cout << "[probe] msf link ready\n";
    return true;
}

void MsfLink::send(std::vector<std::uint8_t> frame) {
    client_.send(std::move(frame));
}

void MsfLink::stop() {
    client_.stop();
}

} // namespace deepsuki::qqnt::cli::probe
