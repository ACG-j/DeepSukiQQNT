#include "offline_checks.hpp"
#include "arguments.hpp"
#include "frame_inspection.hpp"

#include <algorithm>
#include <array>
#include <iostream>

import deepsuki.qqnt.wtlogin.trans_emp;

import deepsuki.qqnt.codec.wire;
import deepsuki.qqnt.crypto.tea;

import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::cli::probe {

int runDryRun(const Args& args) {
    platform::ClientProfile profile;
    std::array<std::uint8_t, 16> guid{};
    if (RAND_bytes(guid.data(), static_cast<int>(guid.size())) != 1) {
        std::cerr << "[dry] could not generate temporary device identifier\n";
        return 1;
    }

    // Heartbeat frame
    const std::string heartbeatCmd = "Heartbeat.Alive";
    const std::array<std::uint8_t, 4> heartbeatBody{0x00, 0x00, 0x00, 0x04};
    const auto heartbeatInner = codec::buildSsoFrame(
        codec::buildSso13Head(heartbeatCmd), heartbeatBody);
    const auto heartbeatFrame = codec::buildServiceFrame(
        codec::ServiceProtocol::Protocol13, codec::EncryptType::None, args.uin,
        args.seq, heartbeatInner);
    std::cout << "[dry] heartbeat frame " << heartbeatFrame.size() << "B\n";

    auto parsedHeartbeat = codec::parseServiceFrame(heartbeatFrame);
    if (!parsedHeartbeat) {
        std::cerr << "[dry] heartbeat self-parse FAILED\n";
        return 1;
    }
    std::cout << "[dry] heartbeat self-parse ok: proto="
              << static_cast<int>(parsedHeartbeat->protocol)
              << " layout=" << parsedHeartbeat->layout
              << " enc=" << static_cast<int>(parsedHeartbeat->encrypt) << "\n";
    {
        codec::Reader sso(parsedHeartbeat->cipher);
        std::span<const std::uint8_t> head;
        std::span<const std::uint8_t> body;
        if (!sso.pref32Incl(head)) {
            std::cerr << "[dry] heartbeat SSO head prefix FAILED\n";
            return 1;
        }
        codec::Reader headReader(head);
        std::string cmd;
        std::string cookies;
        std::string reserved;
        if (!headReader.pref32Incl(cmd) || !headReader.pref32Incl(cookies) ||
            !headReader.pref32Incl(reserved) || cmd != heartbeatCmd ||
            headReader.remaining() != 0) {
            std::cerr << "[dry] heartbeat SSO head FAILED\n";
            return 1;
        }
        if (!sso.pref32Incl(body) ||
            !std::equal(body.begin(), body.end(), heartbeatBody.begin(), heartbeatBody.end())) {
            std::cerr << "[dry] heartbeat SSO body FAILED\n";
            return 1;
        }
        std::cout << "[dry] heartbeat sso: cmd=" << cmd << " reserved=" << reserved.size()
                  << "B body=" << body.size() << "B\n";
    }

    // trans_emp 0x31 packet
    auto qrRequest = wtlogin::buildTransEmp31(profile, guid);
    if (!qrRequest) {
        std::cerr << "[dry] trans_emp build FAILED: " << qrRequest.error() << "\n";
        return 1;
    }
    std::cout << "[dry] trans_emp packet " << qrRequest->packet.size() << "B\n";

    codec::Sso12Options ssoOptions;
    ssoOptions.sequence = args.seq + 2;
    ssoOptions.subAppId = profile.subAppId;
    ssoOptions.command = args.qrCommand;
    ssoOptions.guidHex = toHex(guid);
    ssoOptions.version = profile.version;
    ssoOptions.secInfo.extra = std::vector<std::uint8_t>(48, 0x5a);
    const auto qrInner =
        codec::buildSsoFrame(codec::buildSso12Head(ssoOptions), qrRequest->packet);
    const auto qrFrame = codec::buildServiceFrame(codec::ServiceProtocol::Protocol12,
                                                  codec::EncryptType::Empty, args.uin,
                                                  0, qrInner);
    std::cout << "[dry] trans_emp service frame " << qrFrame.size() << "B\n";
    auto parsedQr = codec::parseServiceFrame(qrFrame);
    if (!parsedQr) {
        std::cerr << "[dry] trans_emp service self-parse FAILED\n";
        return 1;
    }
    auto qrPlain = codec::decryptServicePayload(*parsedQr, crypto::kZeroTeaKey);
    if (!qrPlain) {
        std::cerr << "[dry] trans_emp zero-key decrypt FAILED\n";
        return 1;
    }
    {
        codec::Reader outer(*qrPlain);
        std::span<const std::uint8_t> head;
        std::span<const std::uint8_t> body;
        if (!outer.pref32Incl(head) || !outer.pref32Incl(body)) {
            std::cerr << "[dry] trans_emp SSO prefixes FAILED\n";
            return 1;
        }
        codec::Reader hr(head);
        std::int32_t seq = 0;
        std::int32_t subAppId = 0;
        std::int32_t marker = 0;
        std::uint8_t markerByte = 0;
        std::span<const std::uint8_t> flags;
        std::string tgt;
        std::string cmd;
        std::string cookies;
        std::string guidHex;
        std::string empty;
        std::uint16_t versionLen = 0;
        std::span<const std::uint8_t> version;
        std::string reserved;
        const bool headOk =
            hr.i32(seq) && hr.i32(subAppId) && hr.i32(marker) &&
            hr.raw(10, flags) && hr.u8(markerByte) &&
            std::all_of(flags.begin(), flags.end(), [](std::uint8_t b) { return b == 0; }) &&
            hr.raw(1, flags) && flags[0] == 0 &&
            hr.pref32Incl(tgt) && hr.pref32Incl(cmd) && hr.pref32Incl(cookies) &&
            hr.pref32Incl(guidHex) && hr.pref32Incl(empty) && hr.u16(versionLen) &&
            hr.raw(profile.version.size(), version) && hr.pref32Incl(reserved);
        const auto versionBytes = std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(profile.version.data()),
            profile.version.size());
        if (!headOk || seq != args.seq + 2 || subAppId != profile.subAppId || marker != 2052 ||
            markerByte != 0x02 || cmd != args.qrCommand || !tgt.empty() ||
            guidHex != toHex(guid) || versionLen != 2 + profile.version.size() ||
            !std::equal(version.begin(), version.end(), versionBytes.begin()) ||
            reserved.empty() || hr.remaining() != 0) {
            std::cerr << "[dry] trans_emp SSO head FAILED\n";
            return 1;
        }
        if (body.size() != qrRequest->packet.size() ||
            !std::equal(body.begin(), body.end(), qrRequest->packet.begin())) {
            std::cerr << "[dry] trans_emp SSO body FAILED\n";
            return 1;
        }
        std::cout << "[dry] trans_emp sso: cmd=" << cmd << " payload=" << body.size()
                  << "B reserved=" << reserved.size() << "B\n";
    }
    std::cout << "[dry] all self-checks passed\n";
    return 0;
}

} // namespace deepsuki::qqnt::cli::probe
