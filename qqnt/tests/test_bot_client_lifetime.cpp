#include <atomic>
#include <cstdint>
#include <catch2/catch_test_macros.hpp>
#include <trantor/net/EventLoopThread.h>

#include "mock_msf_runtime_server.hpp"

import std;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.session.bot_session;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

namespace {

// Observe the last copy of the completion, not a timeout with no reply yet.
struct SendProbe {
    std::promise<bool> released;
    bool called{false};
    ~SendProbe() { released.set_value(called); }
};

}  // namespace

TEST_CASE("BotClient drops a pending send reply after destruction without stopping the session") {
    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    messaging_test::MockMsfRuntimeServer mock(loop);
    mock.d2Key.fill(0x32);
    std::shared_ptr<session::BotSession> session;
    std::unique_ptr<runtime::BotClient> client;
    auto probe = std::make_shared<SendProbe>();
    auto released = probe->released.get_future();
    loop->runInLoop([&] {
        // Both endpoints run on this loop, so destruction is strictly between
        // the server receiving PbSendMsg and writing its successful response.
        mock.beforeSendReply = [&] { client.reset(); };
        mock.start();
        session::BotSessionConfig cfg;
        cfg.transport.msf.host = "127.0.0.1";
        cfg.transport.msf.port = mock.msfPort();
        cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
        session = std::make_shared<session::BotSession>(loop, cfg);
        client = std::make_unique<runtime::BotClient>(session);
        runtime::BotClientCallbacks callbacks;
        callbacks.onOnline = [&] {
            client->sendGroupMessage(555001, {protocol::MessageSegment::makeText("fixture")},
                [pending = std::move(probe)](auto) { pending->called = true; });
        };
        client->setCallbacks(std::move(callbacks));
        std::array<uint8_t, 16> a2{0xAA}, d2{0xDD};
        session->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    });

    const auto status = released.wait_for(5s);
    std::promise<bool> stopped;
    auto done = stopped.get_future();
    loop->runInLoop([&] {
        const bool detached = !client && session->isOnline();
        client.reset();
        session.reset();
        stopped.set_value(detached);
    });
    REQUIRE(done.wait_for(3s) == std::future_status::ready);
    CHECK(done.get());
    CHECK(mock.sendMsgCount.load() == 1);
    REQUIRE(status == std::future_status::ready);
    CHECK_FALSE(released.get());
    CHECK(mock.frameError() == "");
}
