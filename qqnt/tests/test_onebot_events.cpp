#include <atomic>
#include <cstdint>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoopThread.h>
#include <trantor/net/TcpConnection.h>
#include <trantor/net/TcpServer.h>

#include "onebot_mock_msf.hpp"

import std;
import deepsuki.qqnt.net.websocket;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.session.bot_session;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;
using onebot_test::Ob11MockMsf;

TEST_CASE("BotClient listener may release the client during online notification") {
    trantor::EventLoopThread loopThread;
    loopThread.run();
    auto* loop = loopThread.getLoop();
    Ob11MockMsf mock(loop);
    mock.d2Key.fill(0x21);
    std::shared_ptr<session::BotSession> sess;
    std::shared_ptr<runtime::BotClient> client;
    std::promise<void> drained;
    auto drainedFuture = drained.get_future();
    std::atomic<bool> late{false};
    loop->runInLoop([&] {
        mock.start();
        session::BotSessionConfig cfg;
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = mock.msfPort();
        cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
        cfg.ssoHeartbeatInterval = 300s;
        sess = std::make_shared<session::BotSession>(loop, cfg);
        client = std::make_shared<runtime::BotClient>(sess);
        runtime::BotClientCallbacks first, second;
        first.onOnline = [&] {
            client.reset();
            loop->queueInLoop([&] { drained.set_value(); });
        };
        second.onOnline = [&] { late.store(true); };
        client->addListener(std::move(first));
        client->addListener(std::move(second));
        std::array<uint8_t, 16> a2{0xAA}, d2{0xDD};
        sess->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    });
    CHECK(drainedFuture.wait_for(4s) == std::future_status::ready);
    CHECK_FALSE(late.load());
    std::promise<void> stopped;
    auto stoppedFuture = stopped.get_future();
    loop->runInLoop([&] {
        client.reset();
        sess.reset();
        stopped.set_value();
    });
    REQUIRE(stoppedFuture.wait_for(3s) == std::future_status::ready);
    CHECK(mock.frameError() == "");
}

TEST_CASE("reverse WebSocket retries after an initially refused connection") {
    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    Ob11MockMsf mock(loop);
    mock.d2Key.fill(0x41);
    std::promise<uint16_t> portPromise;
    auto portFuture = portPromise.get_future();
    loop->runInLoop([&]() {
        mock.start();
        trantor::TcpServer reservation(loop, trantor::InetAddress("127.0.0.1", 0), "reservation", true, false);
        reservation.start();
        const auto port = reservation.address().toPort();
        reservation.stop();
        portPromise.set_value(port);
    });
    REQUIRE(portFuture.wait_for(3s) == std::future_status::ready);
    const auto port = portFuture.get();
    REQUIRE(port != 0);

    session::BotSessionConfig sessionConfig;
    sessionConfig.transport.msf.host = "127.0.0.1";
    sessionConfig.transport.msf.port = mock.msfPort();
    sessionConfig.transport.signUrl = "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
    auto session = std::make_shared<session::BotSession>(loop, sessionConfig);
    auto client = std::make_shared<runtime::BotClient>(session);
    std::array<uint8_t, 16> a2{0xaa}, d2{0xdd};
    session->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    for (int i = 0; i < 100 && !session->isOnline(); ++i) std::this_thread::sleep_for(50ms);
    REQUIRE(session->isOnline());

    onebot11::OneBot11Config config;
    config.enableHttp = false;
    config.enableWs = false;
    config.enableHeartbeats = false;
    config.reverseWsReconnectMs = 200;
    config.reverseWsUrls = {"ws://localhost:" + std::to_string(port) + "/ws"};
    auto server = std::make_unique<onebot11::OneBot11Server>(loop, client, config);
    std::promise<void> started;
    loop->runInLoop([&]() { server->start(); started.set_value(); });
    REQUIRE(started.get_future().wait_for(3s) == std::future_status::ready);
    std::this_thread::sleep_for(600ms);

    std::promise<std::string> handshake;
    auto handshakeFuture = handshake.get_future();
    std::atomic<bool> seen{false};
    std::promise<void> lifecycle;
    auto lifecycleFuture = lifecycle.get_future();
    std::atomic<bool> lifecycleSeen{false};
    std::string handshakeBuffer;
    std::unique_ptr<trantor::TcpServer> listener;
    loop->runInLoop([&]() {
        listener = std::make_unique<trantor::TcpServer>(
            loop, trantor::InetAddress("127.0.0.1", port), "late-listener", true, false);
        listener->setRecvMessageCallback([&](const auto& conn, trantor::MsgBuffer* buffer) {
            const std::string request(buffer->peek(), buffer->readableBytes());
            buffer->retrieveAll();
            if (seen.load()) {
                if (!request.empty() && !lifecycleSeen.exchange(true)) lifecycle.set_value();
                return;
            }
            handshakeBuffer += request;
            if (handshakeBuffer.find("\r\n\r\n") == std::string::npos) return;
            const std::string prefix = "Sec-WebSocket-Key: ";
            const auto start = handshakeBuffer.find(prefix);
            REQUIRE(start != std::string::npos);
            const auto keyStart = start + prefix.size();
            const auto keyEnd = handshakeBuffer.find("\r\n", keyStart);
            REQUIRE(keyEnd != std::string::npos);
            const auto accept = net::computeWsAcceptKey(handshakeBuffer.substr(keyStart, keyEnd - keyStart));
            conn->send("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n");
            seen.store(true);
            handshake.set_value(handshakeBuffer);
        });
        listener->start();
    });
    REQUIRE(handshakeFuture.wait_for(5s) == std::future_status::ready);
    CHECK(handshakeFuture.get().find("X-Self-ID: 10001") != std::string::npos);
    REQUIRE(lifecycleFuture.wait_for(5s) == std::future_status::ready);
    std::promise<void> destroyed;
    loop->runInLoop([&]() {
        server->stop();
        server.reset();
        listener->stop();
        listener.reset();
        client.reset();
        session.reset();
        destroyed.set_value();
    });
    REQUIRE(destroyed.get_future().wait_for(3s) == std::future_status::ready);
    CHECK(mock.frameError() == "");
}

TEST_CASE("OneBot and its sibling endpoint report self messages independently") {
    trantor::EventLoopThread loopThread;
    loopThread.run();
    auto* loop = loopThread.getLoop();
    Ob11MockMsf mock(loop);
    mock.d2Key.fill(0x21);

    std::mutex logMutex;
    std::string hiddenLog;
    std::string shownLog;
    std::unique_ptr<trantor::TcpServer> hiddenHook;
    std::unique_ptr<trantor::TcpServer> shownHook;
    std::shared_ptr<session::BotSession> sess;
    std::shared_ptr<runtime::BotClient> client;
    std::unique_ptr<onebot11::OneBot11Server> hidden;
    std::unique_ptr<onebot11::OneBot11Server> shown;

    std::promise<void> ready;
    loop->runInLoop([&]() {
        mock.start();
        auto arm = [&](std::unique_ptr<trantor::TcpServer>& server, std::string* bucket, const char* name) {
            server = std::make_unique<trantor::TcpServer>(
                loop, trantor::InetAddress("127.0.0.1", 0), name, true, false);
            server->setRecvMessageCallback(
                [bucket, &logMutex](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buffer) {
                    std::lock_guard lock(logMutex);
                    bucket->append(buffer->peek(), buffer->readableBytes());
                    buffer->retrieveAll();
                    if (bucket->find("\r\n\r\n") != std::string::npos) {
                        conn->send("HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    }
                });
            server->start();
        };
        arm(hiddenHook, &hiddenLog, "hidden-self");
        arm(shownHook, &shownLog, "shown-self");

        session::BotSessionConfig sessCfg;
        sessCfg.transport.msf.host = "127.0.0.1";
        sessCfg.transport.msf.port = mock.msfPort();
        sessCfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
        sessCfg.ssoHeartbeatInterval = 300s;
        sess = std::make_shared<session::BotSession>(loop, sessCfg);
        client = std::make_shared<runtime::BotClient>(sess);

        onebot11::OneBot11Config hiddenCfg;
        hiddenCfg.enableHttp = false;
        hiddenCfg.enableWs = false;
        hiddenCfg.enableHeartbeats = false;
        hiddenCfg.reportSelfMessage = false;
        hiddenCfg.httpPostUrls = {
            "http://127.0.0.1:" + std::to_string(hiddenHook->address().toPort()) + "/event"};
        onebot11::OneBot11Config shownCfg = hiddenCfg;
        shownCfg.reportSelfMessage = true;
        shownCfg.httpPostUrls = {
            "http://127.0.0.1:" + std::to_string(shownHook->address().toPort()) + "/event"};
        hidden = std::make_unique<onebot11::OneBot11Server>(loop, client, hiddenCfg);
        shown = std::make_unique<onebot11::OneBot11Server>(loop, client, shownCfg);
        hidden->start();
        shown->start();
        ready.set_value();
    });
    REQUIRE(ready.get_future().wait_for(3s) == std::future_status::ready);

    std::array<uint8_t, 16> a2{0xaa};
    std::array<uint8_t, 16> d2{0xdd};
    sess->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    for (int i = 0; i < 50 && !sess->isOnline(); ++i) {
        std::this_thread::sleep_for(50ms);
    }
    REQUIRE(sess->isOnline());

    loop->runInLoop([&]() {
        mock.pushGroupMessage(666001, 10001, 41, "from-self");
        mock.pushGroupMessage(666001, 20002, 42, "from-other");
    });
    bool sawSplit = false;
    for (int i = 0; i < 50 && !sawSplit; ++i) {
        std::this_thread::sleep_for(50ms);
        std::lock_guard lock(logMutex);
        sawSplit = hiddenLog.find("\"raw_message\":\"from-other\"") != std::string::npos &&
                   shownLog.find("\"raw_message\":\"from-self\"") != std::string::npos;
    }
    {
        std::lock_guard lock(logMutex);
        CHECK(hiddenLog.find("\"raw_message\":\"from-other\"") != std::string::npos);
        CHECK(hiddenLog.find("\"raw_message\":\"from-self\"") == std::string::npos);
        CHECK(shownLog.find("\"raw_message\":\"from-self\"") != std::string::npos);
        CHECK(shownLog.find("\"raw_message\":\"from-other\"") != std::string::npos);
    }

    std::promise<void> stopped;
    loop->runInLoop([&]() {
        hidden->stop();
        shown->stop();
        hidden.reset();
        shown.reset();
        hiddenHook->stop();
        shownHook->stop();
        client.reset();
        sess.reset();
        stopped.set_value();
    });
    REQUIRE(stopped.get_future().wait_for(3s) == std::future_status::ready);
    CHECK(mock.frameError() == "");
}
