#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>
#include <vector>

import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_response_reader;
import deepsuki.qqnt.net.http_server;
import deepsuki.qqnt.net.websocket;

using namespace deepsuki::qqnt::net;

TEST_CASE("Endpoint parsing keeps IPv6, query and scheme defaults", "[http-boundaries]") {
    const auto url = parseSimpleUrl("WSS://[::1]?a=b");
    REQUIRE(url);
    CHECK(url->host == "::1");
    CHECK(url->port == 443);
    CHECK(url->path == "/?a=b");
    CHECK_FALSE(parseSimpleUrl("http://localhost:0/"));
    CHECK_FALSE(parseSimpleUrl("http://localhost:65536/"));
}

TEST_CASE("Request reader consumes one complete body and leaves pipelined bytes", "[http-boundaries]") {
    std::string input = "POST /items?q=a%2Bb HTTP/1.1\r\nContent-Length: 3\r\n\r\nab";
    const auto incomplete = input;
    bool malformed = false;
    CHECK_FALSE(tryConsumeHttpRequest(input, malformed));
    CHECK_FALSE(malformed);
    CHECK(input == incomplete);
    input += "cGET /next";
    const auto request = tryConsumeHttpRequest(input, malformed);
    REQUIRE(request);
    CHECK(request->method == "post");
    CHECK(request->query.at("q") == "a+b");
    CHECK(request->body == "abc");
    CHECK(input == "GET /next");

    input = "POST / HTTP/1.1\r\nContent-Length: 8388609\r\n\r\n";
    CHECK_FALSE(tryConsumeHttpRequest(input, malformed));
    CHECK(malformed);
}

TEST_CASE("WebSocket frame length switches at both extended boundaries", "[http-boundaries]") {
    for (const auto size : {125u, 126u, 65535u, 65536u}) {
        const std::vector<std::uint8_t> payload(size, 0x42);
        const auto frame = encodeWsFrame(1, payload, false);
        const unsigned extra = size < 126 ? 0 : size <= 65535 ? 2 : 8;
        REQUIRE(frame.size() == size + 2 + extra);
        CHECK(frame[0] == 0x81);
        CHECK(frame[1] == (extra == 0 ? size : extra == 2 ? 126 : 127));
        std::uint64_t length = extra ? 0 : frame[1];
        for (unsigned i = 0; i < extra; ++i) {
            length = (length << 8) | frame[2 + i];
        }
        CHECK(length == size);
        CHECK(frame[2 + extra] == 0x42);
    }
}

TEST_CASE("HttpResponseReader extracts Location and Content-Disposition headers", "[http]") {
    deepsuki::qqnt::net::detail::HttpResponseReader reader(1024);
    const std::string_view raw =
        "HTTP/1.1 302 Found\r\n"
        "Location: https://cdn.example.com/file.bin\r\n"
        "Content-Disposition: attachment; filename=\"file.bin\"\r\n"
        "Content-Length: 0\r\n\r\n";
    auto res = reader.feed(raw);
    REQUIRE(res.has_value());
    REQUIRE(res->has_value());
    CHECK((*res)->status == 302);
    CHECK((*res)->location == "https://cdn.example.com/file.bin");
    CHECK((*res)->contentDisposition == "attachment; filename=\"file.bin\"");
    CHECK((*res)->keepAlive);
}

TEST_CASE("Default User-Agent aligns with QQNT client profile", "[http]") {
    CHECK(kDefaultUserAgent.find("QQ/9.9.38-55398") != std::string_view::npos);
    CHECK(kDefaultUserAgent.find("Electron/") != std::string_view::npos);
    CHECK(kDefaultUserAgent.find("DeepSukiQQNT") == std::string_view::npos);
}

TEST_CASE("HttpResponseReader tracks keep-alive state across HTTP versions", "[http]") {
    {
        deepsuki::qqnt::net::detail::HttpResponseReader reader(1024);
        auto res = reader.feed("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 2\r\n\r\nok");
        REQUIRE(res.has_value());
        REQUIRE(res->has_value());
        CHECK_FALSE((*res)->keepAlive);
    }
    {
        deepsuki::qqnt::net::detail::HttpResponseReader reader(1024);
        auto res = reader.feed("HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\nok");
        REQUIRE(res.has_value());
        REQUIRE(res->has_value());
        CHECK_FALSE((*res)->keepAlive);
    }
    {
        deepsuki::qqnt::net::detail::HttpResponseReader reader(1024);
        auto res = reader.feed("HTTP/1.0 200 OK\r\nConnection: keep-alive\r\nContent-Length: 2\r\n\r\nok");
        REQUIRE(res.has_value());
        REQUIRE(res->has_value());
        CHECK((*res)->keepAlive);
    }
}
