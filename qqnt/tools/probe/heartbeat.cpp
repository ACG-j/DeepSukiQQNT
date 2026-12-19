#include "heartbeat.hpp"
#include "arguments.hpp"
#include "frame_inspection.hpp"
#include "msf_link.hpp"

#include <chrono>
#include <iostream>
#include "deepsuki/qqnt/crypto/tea.hpp"

namespace deepsuki::qqnt::cli::probe {

void runHeartbeat(const Args& args, MsfLink& msf) {
    const std::vector<std::pair<std::string, std::array<std::uint8_t, 16>>> zeroOnly = {
        {"zero", crypto::kZeroTeaKey}};

    const std::string heartbeatCmd = "Heartbeat.Alive";
    const std::array<std::uint8_t, 4> heartbeatBody{0x00, 0x00, 0x00, 0x04};
    const auto inner = codec::buildSsoFrame(
        codec::buildSso13Head(heartbeatCmd), heartbeatBody);
    auto frame = codec::buildServiceFrame(codec::ServiceProtocol::Protocol13,
                                          codec::EncryptType::None, args.uin,
                                          args.seq, inner);
    std::cout << "[probe] -> Heartbeat.Alive (" << frame.size() << "B)\n";
    msf.send(std::move(frame));

    if (auto reply = msf.nextFrame(std::chrono::steady_clock::now() +
                                   std::chrono::seconds(args.waitSeconds))) {
        auto parsed = decodeReply(*reply, zeroOnly);
        if (parsed) {
            std::cout << "[probe] <- heartbeat reply: cmd="
                      << (parsed->sso.command == heartbeatCmd ? "Heartbeat.Alive" : "<unexpected>")
                      << " seq=" << parsed->sso.sequence
                      << " ret=" << parsed->sso.retcode
                      << " dataFlag=" << parsed->sso.dataFlag
                      << " payload=" << parsed->sso.payload.size() << "B\n";
        } else {
            std::cout << "[probe] <- frame " << reply->size()
                      << "B (not decodable with zero key)\n";
        }
    } else {
        std::cout << "[probe] no heartbeat reply within " << args.waitSeconds
                  << "s\n";
    }
}

} // namespace deepsuki::qqnt::cli::probe
