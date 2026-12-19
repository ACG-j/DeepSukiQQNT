#include <chrono>
#include <iostream>
#include <utility>

#include "signing.hpp"
#include "arguments.hpp"

namespace deepsuki::qqnt::cli::probe {

std::optional<sign::QSignResult> SigningClient::signPacket(
    const Args& args, std::int32_t sequence, std::span<const std::uint8_t> packet) {
    {
        std::lock_guard lock(state_.mutex);
        state_.signDone = false;
        state_.signedResult.reset();
        state_.signError.clear();
    }
    client_.sign(args.signUrl, args.qrCommand, sequence, packet,
               [&state = state_](std::expected<sign::QSignResult, std::string> result) {
        std::lock_guard lock(state.mutex);
        state.signDone = true;
        if (result) state.signedResult = std::move(*result);
        else state.signError = result.error();
        state.cv.notify_all();
    });
    std::unique_lock lock(state_.mutex);
    if (!state_.cv.wait_for(lock, std::chrono::seconds(args.signWaitSeconds),
                             [&] { return state_.signDone; })) {
        std::cerr << "[qr] qsign timeout\n";
        return std::nullopt;
    }
    if (!state_.signError.empty() || !state_.signedResult) {
        std::cerr << "[qr] qsign failed: " << state_.signError << "\n";
        return std::nullopt;
    }
    return std::move(state_.signedResult);
}

} // namespace deepsuki::qqnt::cli::probe
