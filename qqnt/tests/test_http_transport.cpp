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
import deepsuki.qqnt.net.http_proxy;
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

TEST_CASE("HTTP proxy CONNECT helper validates requests and responses", "[http-transport]") {
    const auto req = net::detail::buildConnectRequest("multimedia.nt.qq.com.cn", 80);
    REQUIRE(req.has_value());
    CHECK(*req == "CONNECT multimedia.nt.qq.com.cn:80 HTTP/1.1\r\nHost: multimedia.nt.qq.com.cn:80\r\n\r\n");

    const auto ipv6Req = net::detail::buildConnectRequest("::1", 443);
    REQUIRE(ipv6Req.has_value());
    CHECK(*ipv6Req == "CONNECT [::1]:443 HTTP/1.1\r\nHost: [::1]:443\r\n\r\n");

    CHECK_FALSE(net::detail::buildConnectRequest("", 80).has_value());
    CHECK_FALSE(net::detail::buildConnectRequest("example.com", 0).has_value());
    CHECK_FALSE(net::detail::buildConnectRequest("bad host\r\nX: 1", 80).has_value());

    const std::string reply = "HTTP/1.0 200 Connection established\r\nProxy-Agent: test\r\n\r\nabc";
    for (std::size_t split = 0; split < reply.size(); ++split) {
        net::detail::HttpProxyHandshake handshake;
        auto first = handshake.feed(std::string_view(reply).substr(0, split));
        REQUIRE(first.has_value());
        if (first->has_value()) {
            CHECK(split >= reply.find("\r\n\r\n") + 4);
            continue;
        }
        auto second = handshake.feed(std::string_view(reply).substr(split));
        REQUIRE(second.has_value());
        REQUIRE(second->has_value());
        CHECK(**second == "abc");
    }

    net::detail::HttpProxyHandshake rejected;
    const auto err = rejected.feed("HTTP/1.1 403 Forbidden\r\n\r\n");
    REQUIRE_FALSE(err.has_value());
    CHECK(err.error().find("403") != std::string::npos);

    net::detail::HttpProxyHandshake oversized;
    CHECK_FALSE(oversized.feed(std::string(net::detail::HttpProxyHandshake::kMaxHeaderBytes + 1, 'x')).has_value());
}

TEST_CASE("asyncHttp and Highway tunnel through HTTP CONNECT proxy", "[http-transport]") {
    bool reject = false;
    SECTION("proxy allows tunnel") {}
    SECTION("proxy rejects CONNECT") { reject = true; }

    trantor::EventLoopThread thread;
    thread.run();
    auto connects = std::make_shared<std::atomic<int>>(0);
    auto lastTarget = std::make_shared<std::string>();
    auto targetHits = std::make_shared<std::atomic<int>>(0);

    trantor::TcpServer proxy(thread.getLoop(), trantor::InetAddress("127.0.0.1", 0), "ProxyTest", true, false);
    proxy.setRecvMessageCallback([connects, lastTarget, targetHits, reject](
                                     const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buffer) {
        const std::string_view chunk(buffer->peek(), buffer->readableBytes());
        if (!conn->hasContext()) {
            const auto end = chunk.find("\r\n\r\n");
            if (end == std::string_view::npos) return;
            const auto lineEnd = chunk.find("\r\n");
            const std::string firstLine(chunk.substr(0, lineEnd));
            buffer->retrieve(end + 4);
            ++*connects;
            *lastTarget = firstLine;
            if (reject) {
                conn->send(std::string("HTTP/1.1 403 Forbidden\r\n\r\n"));
                conn->shutdown();
                return;
            }
            conn->setContext(std::make_shared<std::string>());
            conn->send(std::string("HTTP/1.1 200 Connection established\r\n\r\n"));
            if (buffer->readableBytes() == 0) return;
        }
        auto& req = *conn->getContext<std::string>();
        req.append(buffer->peek(), buffer->readableBytes());
        buffer->retrieveAll();
        const auto end = req.find("\r\n\r\n");
        if (end == std::string::npos) return;
        if (req.starts_with("GET ")) {
            ++*targetHits;
            req.clear();
            conn->send(std::string("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok"));
            conn->shutdown();
        } else if (req.size() - (end + 4) >= 1) {
            ++*targetHits;
            req.clear();
            const std::string ack = "(" + std::string(8, '\0') + ")";
            conn->send("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n" + ack);
            conn->shutdown();
        }
    });
    proxy.start();
    const net::HttpProxy proxyCfg{"127.0.0.1", proxy.address().toPort()};

    auto httpPromise = std::make_shared<std::promise<std::expected<net::AsyncHttpResponse, std::string>>>();
    auto httpFuture = httpPromise->get_future();
    net::asyncHttp(thread.getLoop(), "GET", "http://example.invalid:8088/test", {}, {}, 64,
        [httpPromise](auto value) { httpPromise->set_value(std::move(value)); }, proxyCfg);
    REQUIRE(httpFuture.wait_for(5s) == std::future_status::ready);
    const auto httpRes = httpFuture.get();

    auto hwPromise = std::make_shared<std::promise<std::expected<void, std::string>>>();
    auto hwFuture = hwPromise->get_future();
    highway::detail::uploadWithBudget(
        thread.getLoop(), {"http", "multimedia.invalid", 80, "/cgi-bin/httpconn"}, {{1}, {2}},
        [hwPromise](auto value) { hwPromise->set_value(std::move(value)); },
        {2s, 4s}, proxyCfg);
    REQUIRE(hwFuture.wait_for(5s) == std::future_status::ready);
    const auto hwRes = hwFuture.get();

    proxy.stop();
    if (reject) {
        REQUIRE_FALSE(httpRes.has_value());
        CHECK(httpRes.error().find("403") != std::string::npos);
        REQUIRE_FALSE(hwRes.has_value());
        CHECK(hwRes.error().find("403") != std::string::npos);
        CHECK(targetHits->load() == 0);
    } else {
        REQUIRE(httpRes.has_value());
        CHECK(httpRes->status == 200);
        CHECK(httpRes->body == "ok");
        REQUIRE(hwRes.has_value());
        CHECK(connects->load() == 3);
        CHECK(targetHits->load() == 3);
        CHECK(*lastTarget == "CONNECT multimedia.invalid:80 HTTP/1.1");
    }
}
