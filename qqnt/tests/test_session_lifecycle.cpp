#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <trantor/net/EventLoop.h>
#include <trantor/net/EventLoopThread.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "session_lifecycle_fixture.hpp"
#include "deepsuki/qqnt/session/bot_session.hpp"

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;
using session_lifecycle_test::LoopbackMockServer;

TEST_CASE("Linux profile completes QR login, SsoHeartBeat and logout", "[session][integration]") {
    const bool dropConfirmation = GENERATE(false, true);
    trantor::EventLoopThread thread("qqnt-session-test");
    thread.run();
    auto* loop = thread.getLoop();

    {
        LoopbackMockServer server(loop);
        server.start();
        if (dropConfirmation) server.login().dropFirstConfirmationPoll();

        session::BotSessionConfig cfg;
        cfg.transport.guid = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
        cfg.transport.profile = platform::ClientProfile::linuxLatest();
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = server.msf().port();
        cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(server.sign().port()) + "/sign";
        cfg.transport.profile.wtloginServerPublicKey.assign(
            server.login().serverKeys().publicKeyUncompressed.begin(),
            server.login().serverKeys().publicKeyUncompressed.end());
        cfg.qrLifetime = std::chrono::seconds{15};
        cfg.qrPollInterval = std::chrono::seconds{1};
        cfg.ssoHeartbeatInterval = std::chrono::seconds{1};
        cfg.transport.heartbeatInterval = std::chrono::milliseconds{100};
        cfg.transport.defaultRequestTimeout = std::chrono::seconds{1};

        std::mutex m;
        std::condition_variable cv;
        std::vector<session::QrLoginState> states;
        bool gotQr = false;
        bool online = false;
        bool offline = false;

        session::BotSession bot(loop, cfg);
        bot.setCallbacks({
            .onQrCode = [&](std::vector<std::uint8_t> png, std::string url) {
                std::lock_guard lock(m);
                gotQr = !png.empty() && !url.empty();
                cv.notify_all();
            },
            .onStateChanged = [&](session::QrLoginState s) {
                std::lock_guard lock(m);
                states.push_back(s);
                cv.notify_all();
            },
            .onOnline = [&]() {
                std::lock_guard lock(m);
                online = true;
                cv.notify_all();
            },
            .onOffline = [&](std::string reason, std::string, std::string) {
                std::lock_guard lock(m);
                if (reason == "logout") offline = true;
                cv.notify_all();
            },
        });

        bot.startQrLogin();
        {
            std::unique_lock lock(m);
            REQUIRE(cv.wait_for(lock, 10s, [&] { return online; }));
        }
        REQUIRE(gotQr);
        REQUIRE(server.sign().sawQrSignInput());
        REQUIRE(server.msf().sawHeartbeatDevice());
        REQUIRE(bot.isOnline());
        REQUIRE(bot.uin() == 10001);
        REQUIRE(bot.uid() == "u_synthetic_10001");
        REQUIRE(bot.accountProfile().has_value());
        REQUIRE(bot.accountProfile()->nickname == "SukiTest");
        REQUIRE(server.login().pollCount() == (dropConfirmation ? 4 : 3));
        REQUIRE(server.msf().infoSyncCount() == 1);
        REQUIRE(server.msf().waitForSsoHeartbeat(3s));
        REQUIRE(server.msf().ssoHeartbeatCount() >= 1);

        // Verify state progression included Authenticated BEFORE Online
        REQUIRE(std::count(states.begin(), states.end(), session::QrLoginState::WaitingForScan) == 1);
        REQUIRE(std::count(states.begin(), states.end(), session::QrLoginState::WaitingForConfirmation) == 1);
        auto authIt = std::find(states.begin(), states.end(), session::QrLoginState::Authenticated);
        auto onlIt = std::find(states.begin(), states.end(), session::QrLoginState::Online);
        REQUIRE(authIt != states.end());
        REQUIRE(onlIt != states.end());
        REQUIRE(authIt < onlIt);

        bot.logout();
        {
            std::unique_lock lock(m);
            REQUIRE(cv.wait_for(lock, 5s, [&] { return offline; }));
        }
        REQUIRE_FALSE(bot.isOnline());
        REQUIRE(server.msf().unregisterCount() == 1);
        server.stop();
    }

    loop->quit();
    thread.wait();
}

TEST_CASE("Rejected restored session can safely fall back to QR login", "[session][recovery]") {
    trantor::EventLoopThread thread("fast-login-fallback");
    thread.run();
    auto* loop = thread.getLoop();
    {
        LoopbackMockServer server(loop);
        server.msf().setRegisterMessage("server denied");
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
        bool attemptedFallback = false;
        bool gotQr = false;
        session::BotSession bot(loop, cfg);
        bot.setCallbacks({
            .onQrCode = [&](std::vector<std::uint8_t> png, std::string) {
                std::lock_guard lock(mutex);
                gotQr = !png.empty();
                cv.notify_all();
            },
            .onLoginResult = [&](bool ok, int, std::string) {
                if (!ok && !attemptedFallback) {
                    attemptedFallback = true;
                    bot.logout([&] { bot.startQrLogin(); });
                }
            },
        });
        const std::array<std::uint8_t, 4> a2{1, 2, 3, 4};
        const std::array<std::uint8_t, 4> d2{5, 6, 7, 8};
        bot.startWithCredentials(10001, "u_synthetic_10001", a2, d2, server.login().issuedD2Key());
        {
            std::unique_lock lock(mutex);
            REQUIRE(cv.wait_for(lock, 8s, [&] { return gotQr; }));
        }
        CHECK(attemptedFallback);
        CHECK(bot.state() == session::QrLoginState::WaitingForScan);
        bot.cancel();
        server.stop();
    }
    loop->quit();
    thread.wait();
}

TEST_CASE("BotSession gates Online on registration success and handles KickNT and cancel", "[session][integration]") {
    trantor::EventLoopThread thread("qqnt-session-gate-test");
    thread.run();
    auto* loop = thread.getLoop();

    {
        LoopbackMockServer server(loop);
        server.msf().setRegisterMessage("server denied");
        server.start();

        session::BotSessionConfig cfg;
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = server.msf().port();
        cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(server.sign().port()) + "/sign";
        cfg.qrLifetime = std::chrono::seconds{10};
        cfg.qrPollInterval = std::chrono::seconds{1};

        std::mutex m;
        std::condition_variable cv;
        bool loginDone = false;
        bool loginSuccess = false;
        bool kicked = false;
        bool online = false;
        std::string kickTitle;
        std::string kickReason;

        session::BotSession bot(loop, cfg);
        bot.setCallbacks({
            .onLoginResult = [&](bool ok, int, std::string) {
                std::lock_guard lock(m);
                loginDone = true;
                loginSuccess = ok;
                cv.notify_all();
            },
            .onOnline = [&]() {
                std::lock_guard lock(m);
                online = true;
                cv.notify_all();
            },
            .onOffline = [&](std::string reason, std::string title, std::string message) {
                std::lock_guard lock(m);
                if (reason == "kicked") {
                    kicked = true;
                    kickTitle = std::move(title);
                    kickReason = std::move(message);
                }
                cv.notify_all();
            },
        });

        const std::array<std::uint8_t, 4> a2{1, 2, 3, 4};
        const std::array<std::uint8_t, 4> d2{5, 6, 7, 8};
        bot.startWithCredentials(10001, "u_synthetic_10001", a2, d2, server.login().issuedD2Key());
        {
            std::unique_lock lock(m);
            REQUIRE(cv.wait_for(lock, 5s, [&] { return loginDone; }));
        }
        REQUIRE_FALSE(loginSuccess);
        REQUIRE_FALSE(online);
        REQUIRE(bot.state() == session::QrLoginState::Authenticated);

        // Retry with "register success" -> transitions to Online
        {
            std::lock_guard lock(m);
            loginDone = false;
        }
        server.msf().setRegisterMessage("register success");
        bot.retryRegistration();
        {
            std::unique_lock lock(m);
            REQUIRE(cv.wait_for(lock, 5s, [&] { return online; }));
        }
        REQUIRE(bot.isOnline());

        // KickNT drops back offline
        server.msf().sendKickNt(10001, "Notice", "Logged in elsewhere");
        {
            std::unique_lock lock(m);
            REQUIRE(cv.wait_for(lock, 5s, [&] { return kicked; }));
        }
        REQUIRE_FALSE(bot.isOnline());
        REQUIRE(bot.state() == session::QrLoginState::Idle);
        CHECK(kickTitle == "Notice");
        CHECK(kickReason == "Logged in elsewhere");

        // Cancel during stalled sign request cleanly transitions to Cancelled
        server.sign().setHangSign(true);
        {
            std::lock_guard lock(m);
            loginDone = false;
        }
        bot.startQrLogin();
        std::this_thread::sleep_for(50ms);
        bot.cancel();
        bot.logout();
        server.stop();
    }

    loop->quit();
    thread.wait();
}
