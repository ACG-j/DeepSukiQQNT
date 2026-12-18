#include <catch2/catch_test_macros.hpp>

#include <trantor/net/EventLoop.h>
#include <trantor/net/EventLoopThread.h>
#include <trantor/net/TcpConnection.h>
#include <trantor/net/TcpServer.h>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

#include "session_lifecycle_fixture.hpp"
#include "deepsuki/qqnt/msf/sso_transport.hpp"
#include "deepsuki/qqnt/session/bot_session.hpp"

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;
using session_lifecycle_test::LoopbackMockServer;

TEST_CASE("SSO connection times out when a proxy never responds", "[session][reconnect]") {
    trantor::EventLoopThread thread("qqnt-connect-timeout-test");
    thread.run();
    auto* loop = thread.getLoop();
    {
        trantor::TcpServer proxy(loop, trantor::InetAddress("127.0.0.1", 0), "SilentProxy", true, false);
        proxy.setRecvMessageCallback([](const trantor::TcpConnectionPtr&, trantor::MsgBuffer* buf) {
            buf->retrieveAll();
        });
        std::promise<std::uint16_t> portPromise;
        auto portFuture = portPromise.get_future();
        loop->runInLoop([&] { proxy.start(); portPromise.set_value(proxy.address().toPort()); });
        const auto port = portFuture.get();
        msf::SsoTransportConfig cfg;
        cfg.msf.host = "127.0.0.1";
        cfg.msf.port = 1;
        cfg.msf.proxyHost = "127.0.0.1";
        cfg.msf.proxyPort = port;
        cfg.defaultRequestTimeout = 100ms;
        cfg.signUrl.clear();
        std::promise<std::string> outcome;
        auto result = outcome.get_future();
        msf::SsoTransport transport(loop, cfg);
        transport.connect([&](std::string error) { outcome.set_value(std::move(error)); });
        REQUIRE(result.wait_for(5s) == std::future_status::ready);
        REQUIRE(result.get() == "msf: connection timeout");
        transport.disconnect();
        std::promise<void> stopped;
        auto stoppedFuture = stopped.get_future();
        loop->runInLoop([&] { proxy.stop(); stopped.set_value(); });
        stoppedFuture.wait();
    }
    loop->quit();
    thread.wait();
}

TEST_CASE("BotSession reconnects a placeholder session after transport closure", "[session][reconnect]") {
    trantor::EventLoopThread thread("qqnt-reconnect-test");
    thread.run();
    auto* loop = thread.getLoop();
    {
        LoopbackMockServer server(loop);
        server.usePlaceholderUin();
        server.msf().closeFirstRegistration();
        // Keep the configured 1-second cadence while testing missed heartbeats.
        server.msf().setSsoHeartbeatInterval(0);
        server.start();
        session::BotSessionConfig cfg;
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = server.msf().port();
        cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(server.sign().port()) + "/sign";
        cfg.transport.profile.wtloginServerPublicKey.assign(
            server.login().serverKeys().publicKeyUncompressed.begin(), server.login().serverKeys().publicKeyUncompressed.end());
        cfg.qrPollInterval = 1s;
        cfg.qrLifetime = 15s;
        cfg.reconnectInitialDelay = 50ms;
        cfg.reconnectMaxDelay = 200ms;
        cfg.ssoHeartbeatInterval = 1s;
        cfg.transport.defaultRequestTimeout = 500ms;
        std::mutex mutex;
        std::condition_variable cv;
        int onlineCount = 0, offlineCount = 0;
        std::atomic<bool> cancelOnDisconnect{false};
        session::BotSession bot(loop, cfg);
        bot.setCallbacks({
            .onOnline = [&] { std::lock_guard lock(mutex); ++onlineCount; cv.notify_all(); },
            .onOffline = [&](std::string reason, std::string, std::string) {
                const bool disconnect = reason == "disconnected";
                {
                    std::lock_guard lock(mutex);
                    if (disconnect) ++offlineCount;
                    cv.notify_all();
                }
                if (disconnect && cancelOnDisconnect.load(std::memory_order_relaxed)) bot.cancel();
            },
        });
        bot.startQrLogin();
        {
            std::unique_lock lock(mutex);
            REQUIRE(cv.wait_for(lock, 10s, [&] { return onlineCount == 1; }));
        }
        REQUIRE(bot.uin() == 0);
        REQUIRE(server.msf().infoSyncCount() >= 2);
        server.msf().setRegisterMessage("retry");
        server.msf().closeMsfConnection();
        REQUIRE(server.msf().waitForRejectedRegistration(5s));
        server.msf().setRegisterMessage("register success");
        {
            std::unique_lock lock(mutex);
            REQUIRE(cv.wait_for(lock, 8s, [&] { return onlineCount >= 2; }));
            REQUIRE(offlineCount == 1);
        }
        REQUIRE(bot.isOnline());
        REQUIRE(server.msf().infoSyncCount() >= 4);
        server.msf().ignoreSsoHeartbeat(true);
        {
            std::unique_lock lock(mutex);
            REQUIRE(cv.wait_for(lock, 8s, [&] { return offlineCount >= 2; }));
        }
        server.msf().ignoreSsoHeartbeat(false);
        {
            std::unique_lock lock(mutex);
            REQUIRE(cv.wait_for(lock, 8s, [&] { return onlineCount >= 3; }));
        }
        REQUIRE(bot.isOnline());
        cancelOnDisconnect.store(true, std::memory_order_relaxed);
        server.msf().closeMsfConnection();
        {
            std::unique_lock lock(mutex);
            REQUIRE(cv.wait_for(lock, 5s, [&] { return offlineCount >= 3; }));
            REQUIRE_FALSE(cv.wait_for(lock, 500ms, [&] { return onlineCount >= 4; }));
        }
        REQUIRE(bot.state() == session::QrLoginState::Idle);
        server.stop();
    }
    thread.getLoop()->quit();
    thread.wait();
}

TEST_CASE("Heartbeat.Alive timeout disconnects and BotSession auto-reconnects cleanly",
          "[session][heartbeat][recovery]") {
    trantor::EventLoopThread thread("hb-alive-recovery");
    thread.run();
    auto* loop = thread.getLoop();

    {
        LoopbackMockServer server(loop);
        server.msf().ignoreHeartbeatAlive(true);
        server.start();

        session::BotSessionConfig cfg;
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = server.msf().port();
        cfg.transport.signUrl =
            "http://127.0.0.1:" + std::to_string(server.sign().port()) + "/sign";
        cfg.transport.heartbeatInterval = 120ms;
        cfg.transport.heartbeatTimeout = 180ms;
        cfg.ssoHeartbeatInterval = 300s;
        cfg.autoReconnect = true;
        cfg.reconnectInitialDelay = 50ms;
        cfg.reconnectMaxDelay = 100ms;

        std::mutex m;
        std::condition_variable cv;
        int onlineCount = 0;
        int offlineCount = 0;
        std::string lastOfflineMsg;

        session::BotSession bot(loop, cfg);
        bot.setCallbacks({
            .onOnline = [&]() {
                std::lock_guard lock(m);
                ++onlineCount;
                cv.notify_all();
            },
            .onOffline = [&](std::string reason, std::string, std::string msg) {
                std::lock_guard lock(m);
                if (reason == "disconnected") {
                    ++offlineCount;
                    lastOfflineMsg = std::move(msg);
                    server.msf().ignoreHeartbeatAlive(false);
                }
                cv.notify_all();
            },
        });

        const std::array<std::uint8_t, 4> a2{1, 2, 3, 4};
        const std::array<std::uint8_t, 4> d2{5, 6, 7, 8};
        bot.startWithCredentials(10001, "u_hb_10001", a2, d2, server.login().issuedD2Key());

        {
            std::unique_lock lock(m);
            REQUIRE(cv.wait_for(lock, 5s, [&] { return onlineCount >= 1; }));
            REQUIRE(cv.wait_for(lock, 5s, [&] { return offlineCount >= 1 && onlineCount >= 2; }));
            CHECK(lastOfflineMsg.find("heartbeat timeout") != std::string::npos);
        }
        REQUIRE(bot.isOnline());

        bot.logout();
        server.stop();
    }

    loop->quit();
    thread.wait();
}

TEST_CASE("SsoHeartBeat server response interval adapts polling cadence",
          "[session][heartbeat][interval]") {
    trantor::EventLoopThread thread("sso-hb-interval");
    thread.run();
    auto* loop = thread.getLoop();

    {
        LoopbackMockServer server(loop);
        server.msf().setSsoHeartbeatInterval(30);
        server.start();

        session::BotSessionConfig cfg;
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = server.msf().port();
        cfg.transport.signUrl =
            "http://127.0.0.1:" + std::to_string(server.sign().port()) + "/sign";
        cfg.transport.heartbeatInterval = 10s;
        cfg.ssoHeartbeatInterval = 1s;
        cfg.autoReconnect = false;

        std::mutex m;
        std::condition_variable cv;
        bool online = false;

        session::BotSession bot(loop, cfg);
        bot.setCallbacks({
            .onOnline = [&]() {
                std::lock_guard lock(m);
                online = true;
                cv.notify_all();
            },
        });

        const std::array<std::uint8_t, 4> a2{1, 2, 3, 4};
        const std::array<std::uint8_t, 4> d2{5, 6, 7, 8};
        bot.startWithCredentials(10001, "u_interval_10001", a2, d2, server.login().issuedD2Key());
        {
            std::unique_lock lock(m);
            REQUIRE(cv.wait_for(lock, 5s, [&] { return online; }));
        }
        REQUIRE(server.msf().waitForSsoHeartbeat(2s));
        // If adaptation to 30s did not reschedule away from 1s, another tick would fire within 1.4s.
        std::this_thread::sleep_for(1400ms);
        CHECK(server.msf().ssoHeartbeatCount() == 1);

        bot.logout();
        server.stop();
    }

    loop->quit();
    thread.wait();
}
