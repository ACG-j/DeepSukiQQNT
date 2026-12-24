#include "qr_observation.hpp"
#include "arguments.hpp"
#include "frame_inspection.hpp"
#include "msf_link.hpp"
#include "signing.hpp"

#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>

import deepsuki.qqnt.session.qr_login_flow;
import deepsuki.qqnt.wtlogin.trans_emp;

import deepsuki.qqnt.crypto.tea;

import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::cli::probe {

namespace {

std::string_view pollStateName(wtlogin::QrPollState state) {
    switch (state) {
        case wtlogin::QrPollState::Confirmed: return "confirmed";
        case wtlogin::QrPollState::Expired: return "expired";
        case wtlogin::QrPollState::WaitingForScan: return "waiting_for_scan";
        case wtlogin::QrPollState::WaitingForConfirmation: return "waiting_for_confirmation";
        case wtlogin::QrPollState::Cancelled: return "cancelled";
        case wtlogin::QrPollState::Invalid: return "invalid";
    }
    return "invalid";
}

} // namespace

int observeQr(const Args& args, const platform::ClientProfile& profile,
              MsfLink& msf, SigningClient& signing) {
    std::array<std::uint8_t, 16> guid{};
    if (RAND_bytes(guid.data(), static_cast<int>(guid.size())) != 1) {
        std::cerr << "[qr] could not generate temporary device identifier\n";
        return 1;
    }
    auto request = wtlogin::buildTransEmp31(profile, guid);
    if (!request) {
        std::cerr << "[qr] build failed: " << request.error() << "\n";
        return 1;
    }
    std::cout << "[qr] trans_emp packet " << request->packet.size() << "B\n";

    const std::int32_t signSeq = args.seq + 2;
    std::cout << "[qr] signing request (cmd=" << args.qrCommand
              << " seq=" << signSeq << ")\n";
    auto signedResult = signing.signPacket(args, signSeq, request->packet);
    if (!signedResult) return 1;
    std::cout << "[qr] signature sign=" << signedResult->sign.size()
              << "B token=" << signedResult->token.size()
              << "B extra=" << signedResult->extra.size() << "B\n";

    codec::Sso12Options ssoOptions;
    ssoOptions.sequence = signSeq;
    ssoOptions.subAppId = profile.subAppId;
    ssoOptions.command = args.qrCommand;
    ssoOptions.guidHex = toHex(guid);
    ssoOptions.version = profile.version;
    ssoOptions.secInfo.sign = signedResult->sign;
    ssoOptions.secInfo.token = signedResult->token;
    ssoOptions.secInfo.extra = signedResult->extra;

    const auto inner =
        codec::buildSsoFrame(codec::buildSso12Head(ssoOptions), request->packet);
    auto frame = codec::buildServiceFrame(codec::ServiceProtocol::Protocol12,
                                          codec::EncryptType::Empty, args.uin, 0,
                                          inner);
    std::cout << "[qr] -> " << args.qrCommand << " (" << frame.size() << "B)\n";
    msf.send(std::move(frame));

    const std::vector<std::pair<std::string, std::array<std::uint8_t, 16>>> keys = {
        {"zero", crypto::kZeroTeaKey},
        {"wt-ecdh", request->shareKey},
        {"random", request->randomKey},
    };

    bool gotQr = false;
    std::vector<std::uint8_t> qrSessionSig;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(args.waitSeconds);
    while (!gotQr && std::chrono::steady_clock::now() < deadline) {
        auto reply = msf.nextFrame(deadline);
        if (!reply) {
            break;
        }
        auto parsed = decodeReply(*reply, keys);
        if (!parsed) {
            std::cout << "[qr] <- frame " << reply->size()
                      << "B (not decodable)\n";
            continue;
        }
        std::cout << "[qr] <- reply cmd="
                  << (parsed->sso.command == args.qrCommand ? args.qrCommand : "<unexpected>")
                  << " seq=" << parsed->sso.sequence
                  << " ret=" << parsed->sso.retcode
                  << " dataFlag=" << parsed->sso.dataFlag
                  << " payload=" << parsed->sso.payload.size()
                  << "B key=" << parsed->keyName << "\n";
        if (parsed->sso.command != args.qrCommand || parsed->sso.sequence != signSeq ||
            parsed->sso.retcode != 0) {
            continue;
        }
        auto qr = wtlogin::parseTransEmpReply(parsed->sso.payload,
                                              request->clientPrivate);
        if (!qr) {
            std::cout << "[qr] wtlogin parse failed: " << qr.error() << "\n";
            continue;
        }
        std::cout << "[qr] code2d cmd=0x" << std::hex << qr->command << std::dec
                  << " appId=" << qr->appId
                  << " ret=" << static_cast<int>(qr->retcode)
                  << " sig=" << qr->sig.size() << "B tlvs=" << qr->tlvs.size()
                  << "\n";
        std::string tags;
        for (const auto& tlv : qr->tlvs) {
            if (!tags.empty()) {
                tags += ",";
            }
            char buf[8];
            std::snprintf(buf, sizeof(buf), "0x%02X", tlv.tag);
            tags += buf;
        }
        std::cout << "[qr] tlv tags: " << tags << "\n";
        if (qr->command == 0x31 && qr->retcode == 0 &&
            !qr->qrUrl.empty() && !qr->qrSig.empty()) {
            // QR URLs can embed the QR signature (for example in a query
            // parameter), so neither value is safe to put in a log.
            std::cout << "[qr] QR URL and signature received (redacted; "
                      << qr->qrUrl.size() << "B / " << qr->qrSig.size() << "B)\n";
            qrSessionSig = std::move(qr->sig);
            gotQr = true;
        }
    }
    if (!gotQr) {
        std::cout << "[qr] no QR URL received within " << args.waitSeconds
                  << "s\n";
        return 1;
    }
    if (args.observePoll) {
        session::QrLoginFlow flow;
        const auto interval = std::chrono::seconds(args.pollIntervalSeconds);
        const auto budget = std::chrono::seconds(
            args.pollCount * (args.pollIntervalSeconds + args.waitSeconds +
                              args.signWaitSeconds) + 5);
        if (!flow.start(session::QrLoginFlow::Clock::now(), budget, interval)) {
            std::cerr << "[poll] could not start observation window\n";
            return 1;
        }
        for (int index = 0; index < args.pollCount; ++index) {
            const auto nextPoll = flow.nextPollAt();
            if (!nextPoll) break;
            std::this_thread::sleep_until(*nextPoll); // probe thread, never the I/O loop
            const auto token = flow.beginPoll(session::QrLoginFlow::Clock::now());
            if (!token) {
                std::cerr << "[poll] observation window expired\n";
                return 1;
            }
            auto poll = wtlogin::buildTransEmp12(profile, *request, qrSessionSig);
            if (!poll) {
                std::cerr << "[poll] build failed: " << poll.error() << "\n";
                return 1;
            }
            const std::int32_t pollSeq = signSeq + 1 + index;
            auto pollSignature = signing.signPacket(args, pollSeq, *poll);
            if (!pollSignature) return 1;
            ssoOptions.sequence = pollSeq;
            ssoOptions.secInfo.sign = std::move(pollSignature->sign);
            ssoOptions.secInfo.token = std::move(pollSignature->token);
            ssoOptions.secInfo.extra = std::move(pollSignature->extra);
            const auto pollInner = codec::buildSsoFrame(codec::buildSso12Head(ssoOptions), *poll);
            auto pollFrame = codec::buildServiceFrame(codec::ServiceProtocol::Protocol12,
                                                     codec::EncryptType::Empty, args.uin, 0,
                                                     pollInner);
            std::cout << "[poll] -> status request (" << poll->size() << "B)\n";
            msf.send(std::move(pollFrame));
            const auto pollDeadline = std::chrono::steady_clock::now() +
                                      std::chrono::seconds(args.waitSeconds);
            bool observed = false;
            while (auto reply = msf.nextFrame(pollDeadline)) {
                auto parsed = decodeReply(*reply, keys);
                if (!parsed || parsed->sso.command != args.qrCommand ||
                    parsed->sso.sequence != pollSeq || parsed->sso.retcode != 0) continue;
                auto code2d = wtlogin::decryptTransEmpCode2d(parsed->sso.payload,
                                                             request->clientPrivate);
                if (!code2d) {
                    std::cerr << "[poll] could not decode code2d response\n";
                    return 1;
                }
                auto status = wtlogin::parseTransEmp12Code2d(*code2d, profile.appId);
                if (!code2d->empty()) OPENSSL_cleanse(code2d->data(), code2d->size());
                if (!status) {
                    std::cerr << "[poll] invalid status response: " << status.error() << "\n";
                    return 1;
                }
                std::cout << "[poll] status=" << pollStateName(status->state) << "\n";
                const auto updated = flow.completePoll(*token, *status,
                                                       session::QrLoginFlow::Clock::now());
                observed = updated.has_value() && status->state != wtlogin::QrPollState::Invalid;
                break;
            }
            if (!observed) {
                std::cerr << "[poll] no matching status response\n";
                return 1;
            }
            if (flow.state() == session::QrLoginState::Confirmed) {
                std::cout << "[poll] confirmation observed; ticket exchange is not implemented\n";
                break;
            }
            if (flow.state() == session::QrLoginState::Expired ||
                flow.state() == session::QrLoginState::Cancelled) break;
        }
    }
    return 0;
}

} // namespace deepsuki::qqnt::cli::probe
