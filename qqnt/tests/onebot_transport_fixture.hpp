#pragma once

#include <catch2/catch_test_macros.hpp>
#include <trantor/net/EventLoop.h>
#include <trantor/net/TcpClient.h>
#include <trantor/net/TcpConnection.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace deepsuki::qqnt::onebot_test {

inline std::string sendRawHttpRequest(trantor::EventLoop* loop, uint16_t port, std::string rawReq) {
    auto promise = std::make_shared<std::promise<std::string>>();
    auto future = promise->get_future();
    auto acc = std::make_shared<std::string>();
    auto client = std::make_shared<trantor::TcpClient>(
        loop, trantor::InetAddress("127.0.0.1", port), "TestHttpClient");
    loop->runInLoop([client, promise, acc, rawReq = std::move(rawReq)]() mutable {
        client->setConnectionCallback([rawReq = std::move(rawReq), promise, acc](
                                          const trantor::TcpConnectionPtr& conn) {
            if (conn->connected()) {
                conn->send(rawReq);
            } else {
                promise->set_value(*acc);
            }
        });
        client->setMessageCallback([acc](const trantor::TcpConnectionPtr&, trantor::MsgBuffer* buf) {
            acc->append(buf->peek(), buf->readableBytes());
            buf->retrieveAll();
        });
        client->connect();
    });
    REQUIRE(future.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    return future.get();
}

inline std::vector<uint8_t> buildMaskedClientTextFrame(std::string_view text) {
    std::vector<uint8_t> out;
    out.push_back(0x81);
    if (text.size() < 126) {
        out.push_back(static_cast<uint8_t>(0x80 | text.size()));
    } else {
        out.push_back(static_cast<uint8_t>(0x80 | 126));
        out.push_back(static_cast<uint8_t>((text.size() >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(text.size() & 0xFF));
    }
    const std::array<uint8_t, 4> key{0x11, 0x22, 0x33, 0x44};
    out.insert(out.end(), key.begin(), key.end());
    for (size_t i = 0; i < text.size(); ++i) {
        out.push_back(static_cast<uint8_t>(text[i]) ^ key[i & 3U]);
    }
    return out;
}

inline std::vector<std::string> parseServerWsTextFrames(std::string& buf) {
    std::vector<std::string> frames;
    while (buf.size() >= 2) {
        const uint8_t b1 = static_cast<uint8_t>(buf[1]);
        uint64_t len = b1 & 0x7FU;
        size_t hdr = 2;
        if (len == 126) {
            if (buf.size() < 4) break;
            len = (static_cast<uint64_t>(static_cast<uint8_t>(buf[2])) << 8) |
                  static_cast<uint8_t>(buf[3]);
            hdr = 4;
        }
        if (buf.size() < hdr + len) {
            break;
        }
        frames.emplace_back(buf.substr(hdr, static_cast<size_t>(len)));
        buf.erase(0, hdr + static_cast<size_t>(len));
    }
    return frames;
}

} // namespace deepsuki::qqnt::onebot_test
