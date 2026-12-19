#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoopThread.h>

#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "onebot_transport_fixture.hpp"

import deepsuki.qqnt.milky.api_router;
import deepsuki.qqnt.milky.server;
import deepsuki.qqnt.runtime.bot_client;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

namespace {

class MilkyLoopback {
public:
    MilkyLoopback() {
        thread_.run();
        onLoop([this] {
            milky::MilkyConfig config;
            config.port = 0;
            config.accessToken = "fixture-only";
            config.allowCorsOrigins = "https://fixture.invalid";
            auto bot = std::make_shared<runtime::BotClient>(nullptr);
            server = std::make_unique<milky::MilkyServer>(loop(), std::move(bot), std::move(config));
            server->start();
        });
    }

    ~MilkyLoopback() { onLoop([this] { server.reset(); }); }

    trantor::EventLoop* loop() const { return thread_.getLoop(); }

    template <class F>
    void onLoop(F fn) {
        auto task = std::make_shared<std::packaged_task<void()>>(std::move(fn));
        auto done = task->get_future();
        loop()->queueInLoop([task] { (*task)(); });
        done.get();
    }

    std::string http(std::string raw) const {
        return onebot_test::sendRawHttpRequest(loop(), server->port(), std::move(raw));
    }

    std::string post(std::string_view path, std::string_view body, std::string_view headers = {}) const {
        return http("POST " + std::string(path) + " HTTP/1.1\r\nConnection: close\r\n" +
                    std::string(headers) + "Content-Length: " + std::to_string(body.size()) +
                    "\r\n\r\n" + std::string(body));
    }

    std::unique_ptr<milky::MilkyServer> server;

private:
    trantor::EventLoopThread thread_;
};

constexpr std::string_view kBearer = "Authorization: Bearer fixture-only\r\n";

void checkFailure(const std::string& response, std::string_view status, int retcode, std::string_view message) {
    CHECK(response.starts_with("HTTP/1.1 " + std::string(status) + "\r\n"));
    const auto delimiter = response.find("\r\n\r\n");
    REQUIRE(delimiter != std::string::npos);
    const nlohmann::json expected{
        {"status", "failed"}, {"retcode", retcode}, {"message", message}, {"data", nullptr}};
    CHECK(nlohmann::json::parse(response.substr(delimiter + 4)) == expected);
}

std::string maskedFrame(std::uint8_t opcode, std::string_view payload) {
    auto frame = onebot_test::buildMaskedClientTextFrame(payload);
    frame.front() = static_cast<std::uint8_t>(0x80 | opcode);
    return {frame.begin(), frame.end()};
}

} // namespace

TEST_CASE("Milky HTTP transport distinguishes authentication and route failures", "[milky_split]") {
    MilkyLoopback fixture;
    REQUIRE(fixture.server->port() != 0);

    const auto preflight = fixture.http("OPTIONS /api/none HTTP/1.1\r\nConnection: close\r\n\r\n");
    CHECK(preflight.starts_with("HTTP/1.1 204 No Content\r\n"));
    CHECK(preflight.contains("Access-Control-Allow-Origin: https://fixture.invalid\r\n"));
    CHECK(preflight.ends_with("\r\n\r\n"));
    checkFailure(fixture.post("/api/none", "{"), "401 Unauthorized", 401, "Invalid or missing access_token");
    checkFailure(fixture.post("/api/none?access_token=fixture-only", "{}", "Authorization: Bearer wrong\r\n"),
                 "403 Forbidden", 403, "Invalid or missing access_token");
    checkFailure(fixture.post("/api/none?access_token=fixture-only", "[]"),
                 "400 Bad Request", 400, "Invalid JSON body");
    checkFailure(fixture.post("/event", "{}", kBearer),
                 "404 Not Found", 404, "Expected POST /api/{endpoint}");
    checkFailure(fixture.post("/api/none?access_token=fixture-only", ""),
                 "200 OK", 404, "Unsupported Milky API: none");
}

TEST_CASE("Milky API validates typed parameters and segments before calling the runtime", "[milky_split]") {
    MilkyLoopback fixture;
    const auto post = [&](std::string_view endpoint, std::string_view body) {
        return fixture.post(endpoint, body, kBearer);
    };
    checkFailure(post("/api/get_login_info", "{}"), "200 OK", -500, "BotSession not authenticated");
    checkFailure(post("/api/send_group_message", R"({"group_id":123})"),
                 "200 OK", -400, "'message' must be a JSON array");
    checkFailure(post("/api/send_private_message", R"({"message":[{"type":17}]})"),
                 "200 OK", -400, "Milky segment missing 'type'");
    checkFailure(post("/api/send_group_message", R"({"message":[{"type":"fixture-unknown"}]})"),
                 "200 OK", -400, "Unsupported Milky outgoing segment type: fixture-unknown");
    checkFailure(post("/api/send_group_message", R"({"group_id":"123","message":[{"type":"text"}]})"),
                 "200 OK", -400, "Missing group_id");
    checkFailure(post("/api/send_private_message", R"({"user_id":-1,"message":[{"type":"mention_all"}]})"),
                 "200 OK", -400, "Missing user_id");
    checkFailure(post("/api/get_history_messages", R"({"message_scene":"private","peer_id":123})"),
                 "200 OK", -400, "Only 'group' history with valid 'peer_id' is supported without start_message_seq");
}

TEST_CASE("Milky event WebSocket stays read-only and is closed by stop", "[milky_split]") {
    MilkyLoopback fixture;
    const std::string upgrade = " HTTP/1.1\r\nConnection: Upgrade\r\nUpgrade: websocket\r\n"
                                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n";
    checkFailure(fixture.http("GET /api/none?access_token=fixture-only" + upgrade),
                 "404 Not Found", 404, "Milky WebSocket endpoint is /event");

    struct Exchange {
        std::string bytes;
        bool upgraded = false;
        bool pong = false;
        std::promise<std::string> response;
        std::promise<void> disconnected;
    };
    auto exchange = std::make_shared<Exchange>();
    auto response = exchange->response.get_future();
    auto disconnected = exchange->disconnected.get_future();
    auto client = std::make_shared<trantor::TcpClient>(
        fixture.loop(), trantor::InetAddress("127.0.0.1", fixture.server->port()), "MilkySplitWs");
    fixture.onLoop([&] {
        client->setConnectionCallback([exchange, request = "GET /event/?access_token=fixture-only" + upgrade](
                                          const trantor::TcpConnectionPtr& conn) {
            if (conn->connected()) conn->send(request);
            else exchange->disconnected.set_value();
        });
        client->setMessageCallback([exchange](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
            exchange->bytes.append(buf->peek(), buf->readableBytes());
            buf->retrieveAll();
            if (!exchange->upgraded && exchange->bytes.contains("\r\n\r\n")) {
                exchange->upgraded = true;
                conn->send(maskedFrame(1, R"({"action":"get_login_info"})") + maskedFrame(9, "probe"));
            }
            if (!exchange->pong && exchange->bytes.contains("\x8a\x05probe")) {
                exchange->pong = true;
                exchange->response.set_value(exchange->bytes);
            }
        });
        client->connect();
    });
    REQUIRE(response.wait_for(5s) == std::future_status::ready);
    const auto bytes = response.get();
    CHECK(bytes.starts_with("HTTP/1.1 101 Switching Protocols\r\n"));
    CHECK(bytes.contains("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n"));
    CHECK(bytes.substr(bytes.find("\r\n\r\n") + 4) == "\x8a\x05probe");
    CHECK(fixture.server->wsClientCount() == 1);

    fixture.onLoop([&] { fixture.server->stop(); });
    CHECK(disconnected.wait_for(5s) == std::future_status::ready);
    CHECK_FALSE(fixture.server->isRunning());
    CHECK(fixture.server->port() == 0);
    CHECK(fixture.server->wsClientCount() == 0);
    fixture.onLoop([&] { fixture.server->start(); });
    REQUIRE(fixture.server->port() != 0);
    CHECK(fixture.server->wsClientCount() == 0);
    checkFailure(fixture.post("/api/none", "{}", kBearer), "200 OK", 404, "Unsupported Milky API: none");
}

TEST_CASE("Milky history callbacks belong to one server run", "[milky_split]") {
    auto context = std::make_shared<milky::detail::ApiContext>(nullptr);
    REQUIRE(context->start());
    const milky::detail::HistoryRequest pending(context);
    REQUIRE(pending.lock() == context);
    REQUIRE(context->stop());
    CHECK_FALSE(pending.lock());
    REQUIRE(context->start());
    CHECK_FALSE(pending.lock());
    const milky::detail::HistoryRequest current(context);
    REQUIRE(current.lock() == context);
    context.reset();
    CHECK_FALSE(current.lock());
}
