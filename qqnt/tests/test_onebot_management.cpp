#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoopThread.h>

#include "onebot_transport_fixture.hpp"

import std;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;
using onebot_test::sendRawHttpRequest;

TEST_CASE("management listener isolates actions and requires header authentication") {
    trantor::EventLoopThread loopThread;
    loopThread.run();
    auto* loop = loopThread.getLoop();
    std::shared_ptr<session::BotSession> sess;
    std::shared_ptr<runtime::BotClient> client;
    std::unique_ptr<onebot11::OneBot11Server> server;
    std::promise<void> started;
    auto ready = started.get_future();
    loop->runInLoop([&] {
        sess = std::make_shared<session::BotSession>(loop, session::BotSessionConfig{});
        client = std::make_shared<runtime::BotClient>(sess);
        onebot11::OneBot11Config config;
        config.host = "127.0.0.1";
        config.httpPort = 0;
        config.enableWs = false;
        config.enableHeartbeats = false;
        config.managementOnly = true;
        config.accessToken = "fixture-management-token";
        config.managementHandler = [](const std::string& action, const nlohmann::json&)
            -> std::expected<nlohmann::json, std::string> {
            if (action == "management/status") return nlohmann::json{{"online", false}};
            return std::unexpected("unknown action");
        };
        server = std::make_unique<onebot11::OneBot11Server>(loop, client, config);
        server->start();
        started.set_value();
    });
    REQUIRE(ready.wait_for(3s) == std::future_status::ready);
    const auto port = server->httpPort();
    REQUIRE(port != 0);
    CHECK(sendRawHttpRequest(loop, port, "GET /management/status HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n").find("401 Unauthorized") != std::string::npos);
    CHECK(sendRawHttpRequest(loop, port, "GET /management/status?access_token=fixture-management-token HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n").find("401 Unauthorized") != std::string::npos);
    const std::string header = "Authorization: Bearer fixture-management-token\r\nConnection: close\r\n\r\n";
    const auto ok = sendRawHttpRequest(loop, port, "GET /management/status HTTP/1.1\r\nHost: localhost\r\n" + header);
    CHECK(ok.find("\"online\":false") != std::string::npos);
    const auto browser = sendRawHttpRequest(loop, port, "GET /management/status HTTP/1.1\r\nHost: localhost\r\nOrigin: https://example.test\r\n" + header);
    CHECK(browser.find("403 Forbidden") != std::string::npos);
    const auto denied = sendRawHttpRequest(loop, port, "GET /get_login_info HTTP/1.1\r\nHost: localhost\r\n" + header);
    CHECK(denied.find("405 Method Not Allowed") != std::string::npos);
    std::promise<void> stopped;
    auto done = stopped.get_future();
    loop->runInLoop([&] { server->stop(); server.reset(); client.reset(); sess.reset(); stopped.set_value(); });
    REQUIRE(done.wait_for(3s) == std::future_status::ready);
}
