#include <atomic>
#include <cstdint>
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

namespace {

std::string maskedFrame(uint8_t flags, std::string_view text) {
    auto bytes = onebot_test::buildMaskedClientTextFrame(text);
    bytes.front() = flags;
    return {bytes.begin(), bytes.end()};
}

} // namespace

TEST_CASE("OneBot separate listeners preserve HTTP and WebSocket framing", "[onebot][transport]") {
    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    std::unique_ptr<onebot11::OneBot11Server> server;
    std::promise<void> started;
    loop->runInLoop([&] {
        auto session = std::make_shared<session::BotSession>(loop, session::BotSessionConfig{});
        onebot11::OneBot11Config config;
        config.httpPort = config.wsPort = 0;
        config.enableHeartbeats = false;
        server = std::make_unique<onebot11::OneBot11Server>(
            loop, std::make_shared<runtime::BotClient>(session), config);
        server->start();
        started.set_value();
    });
    REQUIRE(started.get_future().wait_for(3s) == std::future_status::ready);
    const auto http = server->httpPort();
    const auto ws = server->wsPort();
    REQUIRE(http != 0);
    REQUIRE(ws != 0);
    REQUIRE(http != ws);

    const std::string get = "GET /get_status HTTP/1.1\r\nConnection: close\r\n\r\n";
    const std::string upgrade = " HTTP/1.1\r\nConnection: Upgrade\r\nUpgrade: websocket\r\n"
                                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n";
    using onebot_test::sendRawHttpRequest;
    SECTION("HTTP keeps the next request and preserves OneBot-specific headers on errors") {
        const auto response = sendRawHttpRequest(loop, http,
            "GET /get_status HTTP/1.1\r\nConnection: keep-alive\r\n\r\n"
            "POST /get_status HTTP/1.1\r\nContent-Length: 1\r\n\r\n{");
        CHECK(response.starts_with("HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\n"));
        CHECK(response.contains("Connection: keep-alive\r\n"));
        const auto error = response.find("HTTP/1.1 400 Bad Request\r\nContent-Type: application/json\r\n");
        REQUIRE(error != std::string::npos);
        CHECK(response.substr(error).contains("Cache-Control: no-store\r\n"));
        CHECK(response.substr(error).contains("\"retcode\":1400"));
        CHECK(sendRawHttpRequest(loop, ws, get).contains("HTTP disabled on this port"));
        CHECK(sendRawHttpRequest(loop, http, "GET /api" + upgrade).contains("WebSocket disabled on this port"));
    }
    SECTION("API accepts a fragmented command after upgrade and echoes structured values") {
        auto response = sendRawHttpRequest(loop, ws, "GET /api/" + upgrade +
            maskedFrame(0x01, R"({"action":"get_)") + maskedFrame(0x80, R"(status","echo":{"id":17}})") +
            maskedFrame(0x81, R"({"echo":null})") +
            maskedFrame(0x81, R"({"action":"unknown","echo":[1,2]})") +
            maskedFrame(0x81, R"({"action":"get_status"})") + maskedFrame(0x88, ""));
        REQUIRE(response.starts_with("HTTP/1.1 101 Switching Protocols"));
        REQUIRE(response.contains("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n\r\n"));
        response.erase(0, response.find("\r\n\r\n") + 4);
        REQUIRE(response.ends_with(std::string("\x88\0", 2)));
        response.resize(response.size() - 2);
        const auto frames = onebot_test::parseServerWsTextFrames(response);
        REQUIRE(frames.size() == 4);
        const auto ok = nlohmann::json::parse(frames.front());
        CHECK(ok.at("retcode") == 0);
        CHECK(ok.at("echo").at("id") == 17);
        const auto error = nlohmann::json::parse(frames[1]);
        CHECK(error.at("retcode") == 1400);
        CHECK(error.at("echo").is_null());
        const auto unsupported = nlohmann::json::parse(frames[2]);
        CHECK(unsupported.at("retcode") == 1404);
        CHECK(unsupported.at("echo") == nlohmann::json::array({1, 2}));
        CHECK_FALSE(nlohmann::json::parse(frames[3]).contains("echo"));
    }
    SECTION("event-only endpoint sends lifecycle but does not answer actions") {
        auto response = sendRawHttpRequest(loop, ws, "GET /event" + upgrade +
            maskedFrame(0x81, R"({"action":"get_status"})") + maskedFrame(0x88, ""));
        REQUIRE(response.starts_with("HTTP/1.1 101 Switching Protocols"));
        response.erase(0, response.find("\r\n\r\n") + 4);
        REQUIRE(response.ends_with(std::string("\x88\0", 2)));
        response.resize(response.size() - 2);
        const auto frames = onebot_test::parseServerWsTextFrames(response);
        REQUIRE(frames.size() == 1);
        const auto event = nlohmann::json::parse(frames.front());
        CHECK(event.at("meta_event_type") == "lifecycle");
        CHECK(event.at("sub_type") == "connect");
    }
    std::promise<void> stopped;
    loop->runInLoop([&] {
        server->stop();
        server.reset();
        stopped.set_value();
    });
    REQUIRE(stopped.get_future().wait_for(3s) == std::future_status::ready);
}
