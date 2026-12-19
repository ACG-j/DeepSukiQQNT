#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/sign/qsign_client.hpp"
#include "session_mock_channel.hpp"
#include "session_mock_qsign.hpp"

#include <trantor/net/EventLoop.h>
#include <trantor/net/EventLoopThread.h>

#include <chrono>
#include <future>
#include <memory>
#include <utility>

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

TEST_CASE("QSign cancels by ID without swallowing another request's deadline", "[sign_split]") {
    trantor::EventLoopThread thread("qsign-split-test");
    thread.run();
    auto* loop = thread.getLoop();
    session_lifecycle_test::MockChannel channel(loop);
    channel.enableMockChannel(true);
    session_lifecycle_test::MockQSign server(loop, channel);
    server.setHangSign(true);
    std::promise<std::uint16_t> listening;
    auto port = listening.get_future();
    loop->runInLoop([&] {
        server.start(0);
        listening.set_value(server.port());
    });
    const auto url = "http://127.0.0.1:" + std::to_string(port.get()) + "/sign";
    // Stop the listener on its loop even if a Catch assertion unwinds the test.
    struct StopServer {
        trantor::EventLoop* loop;
        session_lifecycle_test::MockQSign& server;
        ~StopServer() {
            std::promise<void> stopped;
            auto done = stopped.get_future();
            loop->runInLoop([&] {
                server.stop();
                stopped.set_value();
            });
            done.wait();
        }
    } stop{loop, server};
    sign::QSignClient client(loop);
    using Response = std::expected<sign::QSignResult, std::string>;
    auto cancelled = std::make_shared<std::promise<Response>>();
    auto expired = std::make_shared<std::promise<Response>>();
    auto cancellation = cancelled->get_future();
    auto expiry = expired->get_future();
    const auto cancelledId = client.signWithTimeout(url, "fixture.cancel", 1, {}, 3s,
        [cancelled](Response result) { cancelled->set_value(std::move(result)); });
    const auto expiredId = client.signWithTimeout(url, "fixture.expire", 2, {}, 100ms,
        [expired](Response result) { expired->set_value(std::move(result)); });
    REQUIRE(cancelledId != 0);
    REQUIRE(expiredId != 0);
    REQUIRE(cancelledId != expiredId);
    client.cancel(cancelledId);
    client.cancel(cancelledId);

    REQUIRE(cancellation.wait_for(5s) == std::future_status::ready);
    const auto aborted = cancellation.get();
    REQUIRE_FALSE(aborted);
    CHECK(aborted.error() == "qsign: cancelled");
    REQUIRE(expiry.wait_for(5s) == std::future_status::ready);
    const auto timedOut = expiry.get();
    REQUIRE_FALSE(timedOut);
    CHECK(timedOut.error() == "qsign: timeout");

    server.setHangSign(false);
    auto completed = std::make_shared<std::promise<Response>>();
    auto completion = completed->get_future();
    client.signWithTimeout(url, "fixture.success", 3, {}, 3s,
        [completed](Response result) { completed->set_value(std::move(result)); });
    REQUIRE(completion.wait_for(5s) == std::future_status::ready);
    const auto reply = completion.get();
    REQUIRE(reply.has_value());
    CHECK(reply->sign == std::vector<std::uint8_t>{0xAA, 0xBB});
}
