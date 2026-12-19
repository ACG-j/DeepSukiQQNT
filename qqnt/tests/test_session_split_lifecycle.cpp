#include "session_lifecycle_fixture.hpp"
#include "deepsuki/qqnt/session/bot_session.hpp"

#include <catch2/catch_test_macros.hpp>
#include <trantor/net/EventLoop.h>
#include <trantor/net/EventLoopThread.h>
#include <trantor/net/TcpClient.h>

#include <array>
#include <chrono>
#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace std::chrono_literals;
namespace session = deepsuki::qqnt::session;
using session::QrLoginState;
using session_lifecycle_test::LoopbackMockServer;

session::BotSessionConfig loopbackConfig(LoopbackMockServer& server) {
    session::BotSessionConfig cfg;
    cfg.transport.msf.host = "127.0.0.1";
    cfg.transport.msf.port = server.msf().port();
    cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(server.sign().port()) + "/sign";
    const auto& key = server.login().serverKeys().publicKeyUncompressed;
    cfg.transport.profile.wtloginServerPublicKey.assign(key.begin(), key.end());
    cfg.autoReconnect = false;
    return cfg;
}

struct LoginCompletion {
    bool success;
    int retcode;
    std::string message;
    QrLoginState snapshot;
};
} // namespace

TEST_CASE("BotSession cancels synchronously from the QR callback and can start again",
          "[session_split][session][integration]") {
    trantor::EventLoopThread thread("session-split-cancel");
    thread.run();
    auto* loop = thread.getLoop();
    LoopbackMockServer server(loop);
    server.start();
    auto cfg = loopbackConfig(server);
    cfg.qrLifetime = 15s;
    cfg.qrPollInterval = 1s;

    std::vector<QrLoginState> states;
    std::promise<LoginCompletion> first;
    std::promise<LoginCompletion> second;
    auto firstResult = first.get_future();
    auto secondResult = second.get_future();
    unsigned qrCount = 0;
    unsigned results = 0;
    std::array<bool, 2> qrObserved{};
    session::BotSession bot(loop, cfg);
    bot.setCallbacks({
        .onQrCode = [&](std::vector<std::uint8_t> png, std::string url) {
            if (qrCount < qrObserved.size()) {
                qrObserved[qrCount] = !png.empty() && !url.empty() &&
                                      bot.state() == QrLoginState::WaitingForScan;
            }
            if (++qrCount == 1) bot.cancel();
        },
        .onStateChanged = [&](QrLoginState state) { states.push_back(state); },
        .onLoginResult = [&](bool ok, int code, std::string message) {
            LoginCompletion result{ok, code, std::move(message), bot.state()};
            if (++results == 1) first.set_value(std::move(result));
            if (results == 2) second.set_value(std::move(result));
        },
    });

    bot.startQrLogin();
    REQUIRE(firstResult.wait_for(5s) == std::future_status::ready);
    const auto cancelled = firstResult.get();
    CHECK_FALSE(cancelled.success);
    CHECK(cancelled.retcode == -1);
    CHECK(cancelled.message == "login cancelled");
    CHECK(cancelled.snapshot == QrLoginState::Cancelled);
    CHECK(server.login().pollCount() == 0);

    bot.startQrLogin();
    REQUIRE(secondResult.wait_for(10s) == std::future_status::ready);
    const auto online = secondResult.get();
    CHECK(online.success);
    CHECK(online.retcode == 0);
    CHECK(online.snapshot == QrLoginState::Online);
    CHECK(qrCount == 2);
    CHECK(qrObserved[0]);
    CHECK(qrObserved[1]);
    REQUIRE(states.size() >= 4);
    CHECK(states[0] == QrLoginState::WaitingForScan);
    CHECK(states[1] == QrLoginState::Cancelled);
    CHECK(states[2] == QrLoginState::WaitingForScan);
    CHECK(states.back() == QrLoginState::Online);
    server.stop();
}

TEST_CASE("BotSession publishes the cleared identity before logout observers and completion",
          "[session_split][session][integration]") {
    trantor::EventLoopThread thread("session-split-logout");
    thread.run();
    auto* loop = thread.getLoop();
    LoopbackMockServer server(loop);
    server.start();
    std::promise<void> online;
    auto onlineResult = online.get_future();
    std::promise<void> complete;
    auto completion = complete.get_future();
    std::vector<std::string> events;
    std::string offlineTitle;
    bool snapshotCleared = false;
    bool finishedOnLoop = false;

    session::BotSession bot(loop, loopbackConfig(server));
    bot.setCallbacks({
        .onStateChanged = [&](QrLoginState state) {
            if (state == QrLoginState::Idle) {
                events.emplace_back("idle");
                snapshotCleared = bot.state() == QrLoginState::Idle && !bot.isAuthenticated() &&
                                  bot.uin() == 0 && bot.uid().empty();
            }
        },
        .onOnline = [&] { online.set_value(); },
        .onOffline = [&](std::string reason, std::string title, std::string) {
            events.push_back(std::move(reason));
            offlineTitle = std::move(title);
        },
    });
    const std::array<std::uint8_t, 4> a2{1, 2, 3, 4};
    const std::array<std::uint8_t, 4> d2{5, 6, 7, 8};
    bot.startWithCredentials(10001, "u_synthetic_10001", a2, d2, server.login().issuedD2Key());
    REQUIRE(onlineResult.wait_for(5s) == std::future_status::ready);
    REQUIRE(bot.isOnline());
    CHECK(bot.uin() == 10001);
    CHECK(bot.uid() == "u_synthetic_10001");

    bot.logout([&] {
        events.emplace_back("after");
        finishedOnLoop = loop->isInLoopThread();
        complete.set_value();
    });
    REQUIRE(completion.wait_for(6s) == std::future_status::ready);
    CHECK(snapshotCleared);
    CHECK(finishedOnLoop);
    CHECK(offlineTitle == "Logout");
    CHECK(events == std::vector<std::string>{"idle", "logout", "after"});
    CHECK(server.msf().unregisterCount() == 1);
    server.stop();
}

TEST_CASE("session fixture reports a rejected frame on the test thread", "[session][integration]") {
    trantor::EventLoopThread thread("session-frame-error");
    thread.run();
    auto* loop = thread.getLoop();
    LoopbackMockServer server(loop);
    server.start();

    auto closed = std::make_shared<std::promise<void>>();
    auto result = closed->get_future();
    auto client = std::make_shared<trantor::TcpClient>(
        loop, trantor::InetAddress("127.0.0.1", server.msf().port()), "invalid-frame");
    loop->runInLoop([client, closed] {
        client->setConnectionCallback([closed](const trantor::TcpConnectionPtr& conn) {
            if (conn->connected()) {
                conn->send("\0\0\0\4", 4);  // Length prefix without a service header.
            } else {
                closed->set_value();
            }
        });
        client->connect();
    });
    REQUIRE(result.wait_for(5s) == std::future_status::ready);
    REQUIRE_THROWS_AS(server.stop(), std::runtime_error);
}
