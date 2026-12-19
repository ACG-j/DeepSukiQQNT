#include <catch2/catch_test_macros.hpp>
#include <trantor/net/EventLoopThread.h>
#include <trantor/net/TcpServer.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

import deepsuki.qqnt.highway.upload_budget;
import deepsuki.qqnt.net.async_http;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_response_reader;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;
using net::detail::HttpResponseReader;

TEST_CASE("HTTP response framing is independent of read boundaries", "[http-transport]") {
    for (const std::string message : {
        "HTTP/1.1 200 OK\r\ncOnTeNt-LeNgTh:\t5 \r\n\r\nhello",
        "HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello",
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n2;x=1\r\nhe\r\n3\r\nllo\r\n0\r\nX-Note: done\r\n\r\n"
    }) {
        for (std::size_t split = 0; split < message.size(); ++split) {
            HttpResponseReader reader(5);
            const auto part = reader.feed(std::string_view(message).substr(0, split));
            REQUIRE(part.has_value());
            REQUIRE_FALSE(part->has_value());
            auto result = reader.feed(std::string_view(message).substr(split));
            REQUIRE(result.has_value());
            REQUIRE(result->has_value());
            CHECK((**result).status == 200);
            CHECK((**result).body == "hello");
        }
    }
}

TEST_CASE("HTTP honors EOF framing only when no explicit length applies", "[http-transport]") {
    HttpResponseReader reader(4);
    auto part = reader.feed("HTTP/1.0 200 OK\r\nX-Content-Length: 1\r\n\r\ndata");
    REQUIRE(part.has_value());
    CHECK_FALSE(part->has_value());
    const auto completed = reader.feed({}, true);
    REQUIRE(completed.has_value());
    REQUIRE(completed->has_value());
    CHECK((**completed).body == "data");

    for (const std::string line : {"204 No Content\r\n", "200 OK\r\nContent-Length: 0\r\n"}) {
        auto empty = HttpResponseReader(4).feed("HTTP/1.1 " + line + "\r\n");
        REQUIRE(empty.has_value());
        REQUIRE(empty->has_value());
        CHECK((**empty).body.empty());
    }
    auto result = HttpResponseReader(4, true).feed("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n");
    REQUIRE(result.has_value());
    REQUIRE(result->has_value());
    CHECK((**result).body.empty());
}

TEST_CASE("HTTP rejects incomplete, ambiguous and oversized responses", "[http-transport]") {
    const std::string status = "HTTP/1.1 200 OK\r\n";
    for (const std::string fields : {
        "Content-Length: 4\r\n\r\nabc", "Content-Length: 4abc\r\n\r\nabcd",
        "Content-Length: 5\r\n\r\n", "Content-Length: 2\r\nContent-Length: 3\r\n\r\nabc",
        "Content-Length: 2\r\nTransfer-Encoding: chunked\r\n\r\n",
        "Transfer-Encoding: chunked\r\nContent-Length: 2\r\n\r\n",
        "Transfer-Encoding: chunked\r\n\r\n2\r\nab\r\n",
        "Transfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n",
        "Transfer-Encoding: gzip\r\n\r\n", "\r\nabcde"
    }) {
        INFO(fields);
        CHECK_FALSE(HttpResponseReader(4).feed(status + fields, true).has_value());
    }
    CHECK_FALSE(HttpResponseReader(4).feed(status + "X: " + std::string(65536, 'x') + "\r\n\r\n").has_value());
    CHECK_FALSE(HttpResponseReader(4).feed(status + "Content-Length: 5\r\n\r\n").has_value());
    CHECK_FALSE(HttpResponseReader(4).feed("HTTP/1.1 2000 Invalid\r\n\r\n", true).has_value());
    CHECK_FALSE(HttpResponseReader(4).feed("HTTP/1.1 ", true).has_value());
}

TEST_CASE("HTTP partial fixed response settles once with an error", "[http-transport]") {
    trantor::EventLoopThread thread;
    thread.run();
    trantor::TcpServer server(thread.getLoop(), trantor::InetAddress("127.0.0.1", 0), "HttpTest", true, false);
    server.setRecvMessageCallback([](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buffer) {
        if (std::string_view(buffer->peek(), buffer->readableBytes()).find("\r\n\r\n") == std::string_view::npos) return;
        buffer->retrieveAll();
        conn->send(std::string("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nabc"));
        conn->shutdown();
    });
    server.start();
    auto count = std::make_shared<std::atomic<int>>(0);
    auto promise = std::make_shared<std::promise<std::expected<net::AsyncHttpResponse, std::string>>>();
    auto future = promise->get_future();
    net::asyncHttp(thread.getLoop(), "GET", "http://" + server.ipPort() + "/", {}, {}, 4,
        [promise, count](auto value) {
            if (++*count == 1) promise->set_value(std::move(value));
        });
    const auto status = future.wait_for(5s);
    server.stop();
    REQUIRE(status == std::future_status::ready);
    const auto result = future.get();
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().find("complete response") != std::string::npos);
    CHECK(count->load() == 1);
}

TEST_CASE("Highway bounds quiet uploads and advances after each acknowledgement", "[http-transport]") {
    using highway::detail::UploadBudget;
    UploadBudget budget{2s, 4s};
    bool answer = false;
    SECTION("per-frame deadline") { budget.frame = 500ms; }
    SECTION("whole-upload deadline") { budget.total = 500ms; }
    SECTION("two independent connections") { answer = true; }

    trantor::EventLoopThread thread;
    thread.run();
    trantor::TcpServer server(thread.getLoop(), trantor::InetAddress("127.0.0.1", 0), "UploadTest", true, false);
    auto received = std::make_shared<std::atomic<int>>(0);
    server.setRecvMessageCallback([received, answer](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buffer) {
        const auto request = std::string_view(buffer->peek(), buffer->readableBytes());
        const auto end = request.find("\r\n\r\n");
        if (end == request.npos || request.size() - end < 5) return; // headers and one fixture byte
        buffer->retrieveAll();
        ++*received;
        if (!answer) return;
        const std::string ack = "(" + std::string(8, '\0') + ")";
        conn->send("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n" + ack);
        conn->shutdown();
    });
    server.start();
    auto count = std::make_shared<std::atomic<int>>(0);
    auto promise = std::make_shared<std::promise<std::expected<void, std::string>>>();
    auto future = promise->get_future();
    highway::detail::uploadWithBudget(
        thread.getLoop(), {"http", "127.0.0.1", server.address().toPort(), "/"}, {{1}, {2}},
        [promise, count](auto value) {
            if (++*count == 1) promise->set_value(std::move(value));
        }, budget);
    const auto status = future.wait_for(5s);
    server.stop();
    REQUIRE(status == std::future_status::ready);
    const auto result = future.get();
    if (answer) {
        CHECK(result.has_value());
        CHECK(received->load() == 2);
    } else {
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error() == "Highway upload timed out");
        CHECK(received->load() == 1);
    }
    CHECK(count->load() == 1);
}
