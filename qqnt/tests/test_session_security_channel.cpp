#include <catch2/catch_test_macros.hpp>

#include <trantor/net/EventLoop.h>
#include <trantor/net/EventLoopThread.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "session_lifecycle_fixture.hpp"
#include "deepsuki/qqnt/session/bot_session.hpp"

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;
using session_lifecycle_test::LoopbackMockServer;

TEST_CASE("The security handshake and its report wait for login tickets", "[session][channel]") {
    trantor::EventLoopThread thread("early-security-request");
    thread.run();
    auto* loop = thread.getLoop();
    {
        LoopbackMockServer server(loop);
        server.channel().enableMockChannel(true);
        server.channel().enableEarlyA2();
        server.start();
        session::BotSessionConfig cfg;
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = server.msf().port();
        cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(server.sign().port()) + "/sign";
        cfg.transport.profile.wtloginServerPublicKey.assign(
            server.login().serverKeys().publicKeyUncompressed.begin(), server.login().serverKeys().publicKeyUncompressed.end());
        cfg.qrLifetime = 15s;
        cfg.qrPollInterval = 1s;
        std::mutex mutex;
        std::condition_variable cv;
        bool online = false;
        session::BotSession bot(loop, cfg);
        bot.setCallbacks({.onOnline = [&] { std::lock_guard lock(mutex); online = true; cv.notify_all(); }});
        bot.startQrLogin();
        {
            std::unique_lock lock(mutex);
            REQUIRE(cv.wait_for(lock, 10s, [&] { return online; }));
        }
        REQUIRE(server.channel().waitForEarlyA2Completion(5s));
        CHECK(server.channel().earlyA2Authenticated());
        CHECK(server.channel().earlyReportAuthenticated());
        CHECK_FALSE(server.channel().registeredBeforeSecurityCompletion());
        bot.logout();
        server.stop();
    }
    loop->quit();
    thread.wait();
}

TEST_CASE("SecurityChannelProxy relays pre-login and post-login O3 requests and closes on logout",
          "[session][channel]") {
    trantor::EventLoopThread thread("sec-channel-flow");
    thread.run();
    auto* loop = thread.getLoop();

    {
        LoopbackMockServer server(loop);
        server.channel().enableMockChannel(true);
        server.sign().requireSignKey(true);
        server.start();

        session::BotSessionConfig cfg;
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = server.msf().port();
        cfg.transport.signUrl =
            "http://127.0.0.1:" + std::to_string(server.sign().port()) + "/sign";
        cfg.transport.signApiKey = "session-fixture-key";
        cfg.transport.profile.wtloginServerPublicKey.assign(
            server.login().serverKeys().publicKeyCompressed.begin(),
            server.login().serverKeys().publicKeyCompressed.end());
        cfg.qrLifetime = 30s;
        cfg.qrPollInterval = 1s;
        cfg.ssoHeartbeatInterval = 300s;

        std::mutex m;
        std::condition_variable cv;
        bool gotQr = false;
        bool online = false;
        std::vector<std::string> diagnostics;

        session::BotSession bot(loop, cfg);
        bot.setCallbacks({
            .onQrCode = [&](std::vector<std::uint8_t>, std::string) {
                std::lock_guard lock(m);
                gotQr = true;
                cv.notify_all();
            },
            .onOnline = [&]() {
                std::lock_guard lock(m);
                online = true;
                cv.notify_all();
            },
            .onDiagnostic = [&](std::string, std::string message) {
                std::lock_guard lock(m);
                diagnostics.push_back(std::move(message));
                cv.notify_all();
            },
        });

        bot.startQrLogin();
        {
            std::unique_lock lock(m);
            REQUIRE(cv.wait_for(lock, 5s, [&] { return gotQr; }));
            REQUIRE(cv.wait_for(lock, 5s, [&] { return online; }));
        }
        REQUIRE(server.channel().waitForChannelCompletions(5s));
        CHECK(server.channel().sawPreChannelSso());
        CHECK(server.channel().sawPostChannelSso());
        CHECK(server.channel().postChannelUinMatched());
        CHECK(server.channel().preChannelCompleted());
        CHECK(server.channel().postChannelCompleted());
        CHECK_FALSE(server.channel().registeredBeforeSecurityCompletion());
        {
            std::lock_guard lock(m);
            CHECK(std::any_of(diagnostics.begin(), diagnostics.end(), [](const std::string& message) {
                return message.find("安全通道初始化完成") != std::string::npos;
            }));
            CHECK(std::any_of(diagnostics.begin(), diagnostics.end(), [](const std::string& message) {
                return message == "安全通道上报请求已响应";
            }));
            for (const auto& message : diagnostics) {
                CHECK(message.find("session-fixture-key") == std::string::npos);
                CHECK(message.find("10001") == std::string::npos);
            }
        }

        bot.logout();
        REQUIRE(server.channel().waitForChannelClose(5s));
        CHECK(server.channel().channelClosed());
        server.stop();
    }

    loop->quit();
    thread.wait();
}
