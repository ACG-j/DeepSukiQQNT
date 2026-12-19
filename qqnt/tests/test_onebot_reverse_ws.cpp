#include <atomic>
#include <cstdint>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoopThread.h>
#include <trantor/net/TcpServer.h>

#include "onebot_mock_msf.hpp"

import std;
import deepsuki.qqnt.net.websocket;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

namespace {

std::string frame(uint8_t flags, std::string_view payload) {
    std::string bytes{static_cast<char>(flags), static_cast<char>(payload.size())};
    return bytes.append(payload);
}

struct Peer {
    bool reconnect = false;
    int handshakes = 0;
    enum class Phase { Upgrade, Text, Pong };
    Phase phase = Phase::Upgrade;
    std::vector<int> replies;
    std::promise<void> done;
    std::string buffer;
    net::WsReaderState reader;

    void receive(const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* data) {
        buffer.append(data->peek(), data->readableBytes());
        data->retrieveAll();
        if (phase == Phase::Upgrade) {
            if (!buffer.contains("\r\n\r\n")) return;
            const std::string header = "Sec-WebSocket-Key: ";
            const auto pos = buffer.find(header) + header.size();
            const auto key = buffer.substr(pos, buffer.find("\r\n", pos) - pos);
            buffer.clear();
            ++handshakes;
            phase = Phase::Text;
            conn->send("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       "Sec-WebSocket-Accept: " + net::computeWsAcceptKey(key) + "\r\n\r\n");
            return;
        }
        if (phase == Phase::Pong) {
            if (buffer.size() < 6) return;
            if (uint8_t(buffer[0]) != 0x8a || uint8_t(buffer[1]) != 0x80) return;
            buffer.erase(0, 6);
            if (reconnect) {
                phase = Phase::Upgrade;
                conn->forceClose();
            } else {
                phase = Phase::Text;
                sendContinuation(conn);
            }
            return;
        }
        net::drainWsFrames(conn, buffer, reader, false, [&](std::string_view payload) {
            const auto response = nlohmann::json::parse(payload);
            if (response.value("sub_type", "") == "connect") {
                if (handshakes == 1) {
                    // Receiving the pong proves the first fragment was consumed in a previous read.
                    phase = Phase::Pong;
                    conn->send(frame(0x01, R"({"action":"get_)") + frame(0x89, ""));
                } else {
                    sendContinuation(conn);
                }
            } else if (response.contains("echo")) {
                const int echo = response.at("echo");
                if (response.at("retcode") == 0) replies.push_back(echo);
                if (echo == 2) done.set_value();
            }
        });
    }

    static void sendContinuation(const trantor::TcpConnectionPtr& conn) {
        // A second, complete synchronous action marks the end of the observed replies.
        conn->send(frame(0x80, R"(status","echo":1})") + frame(0x81, R"({"action":"get_status","echo":2})"));
    }
};

} // namespace

TEST_CASE("Reverse WebSocket fragments belong to one connection", "[reverse-ws]") {
    Peer peer;
    SECTION("retain fragments across reads") { peer.reconnect = false; }
    SECTION("discard fragments after reconnect") { peer.reconnect = true; }
    CAPTURE(peer.reconnect);

    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    onebot_test::Ob11MockMsf mock(loop);
    mock.d2Key.fill(0x41);
    std::unique_ptr<trantor::TcpServer> listener;
    std::promise<uint16_t> ready;
    loop->runInLoop([&] {
        mock.start();
        listener = std::make_unique<trantor::TcpServer>(loop, trantor::InetAddress("127.0.0.1", 0), "peer", true, false);
        listener->setRecvMessageCallback([&peer](const auto& conn, auto* buf) { peer.receive(conn, buf); });
        listener->start();
        ready.set_value(listener->address().toPort());
    });
    auto listening = ready.get_future();
    REQUIRE(listening.wait_for(3s) == std::future_status::ready);
    const auto port = listening.get();

    session::BotSessionConfig cfg;
    cfg.transport.msf.host = "127.0.0.1";
    cfg.transport.msf.port = mock.msfPort();
    cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
    auto session = std::make_shared<session::BotSession>(loop, cfg);
    auto client = std::make_shared<runtime::BotClient>(session);
    std::array<uint8_t, 16> a2{0xaa}, d2{0xdd};
    session->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    for (int i = 0; i < 100 && !session->isOnline(); ++i) std::this_thread::sleep_for(50ms);
    REQUIRE(session->isOnline());

    onebot11::OneBot11Config config;
    config.enableHttp = config.enableWs = config.enableHeartbeats = false;
    config.reverseWsReconnectMs = 200;
    config.reverseWsUrls = {"ws://127.0.0.1:" + std::to_string(port) + "/ws"};
    auto server = std::make_unique<onebot11::OneBot11Server>(loop, client, config);
    auto reply = peer.done.get_future();
    loop->runInLoop([&] { server->start(); });
    const auto status = reply.wait_for(5s);
    std::promise<void> stopped;
    loop->runInLoop([&] {
        server.reset();
        listener->stop();
        listener.reset();
        client.reset();
        session.reset();
        stopped.set_value();
    });
    REQUIRE(stopped.get_future().wait_for(3s) == std::future_status::ready);
    CHECK(mock.frameError() == "");
    REQUIRE(status == std::future_status::ready);
    const std::vector<int> expected = peer.reconnect ? std::vector{2} : std::vector{1, 2};
    CHECK(peer.replies == expected);
}
