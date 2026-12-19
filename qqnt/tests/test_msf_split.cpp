// GCC -O0: include <atomic> before module imports to avoid duplicate memory_order operators.
#include <atomic>
#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/msf/sso_transport.hpp"

#include <trantor/net/EventLoop.h>
#include <trantor/net/EventLoopThread.h>

#include <array>
#include <chrono>
#include <future>
#include <memory>
#include <utility>

#include "mock_msf_runtime_server.hpp"

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

TEST_CASE("SSO correlates explicit sequences across cancellation, expiry and reuse", "[msf_split]") {
    trantor::EventLoopThread thread("sso-split-test");
    thread.run();
    auto* loop = thread.getLoop();
    messaging_test::MockMsfRuntimeServer server(loop);
    std::promise<std::uint16_t> listening;
    auto port = listening.get_future();
    loop->runInLoop([&] {
        server.start();
        listening.set_value(server.msfPort());
    });

    msf::SsoTransportConfig config;
    config.msf.host = "127.0.0.1";
    config.msf.port = port.get();
    config.signUrl.clear();
    config.heartbeatInterval = 0ms;
    config.defaultRequestTimeout = 3s;
    msf::SsoTransport transport(loop, config);
    const std::array<std::uint8_t, 1> credential{0x01};
    transport.setCredentials(10001, "fixture-uid", credential, credential, server.d2Key);
    auto connected = std::make_shared<std::promise<std::string>>();
    auto connection = connected->get_future();
    transport.connect([connected](std::string error) { connected->set_value(std::move(error)); });
    REQUIRE(connection.wait_for(5s) == std::future_status::ready);
    REQUIRE(connection.get().empty());

    using Response = std::expected<codec::SsoResponse, msf::SsoError>;
    constexpr std::int32_t sequence = 5100001;
    msf::SsoRequestOptions unanswered;
    unanswered.command = "fixture.unanswered"; // The loopback fixture ignores unknown commands.
    unanswered.explicitSequence = sequence;
    unanswered.signIfWhitelisted = false;
    auto cancelled = std::make_shared<std::promise<Response>>();
    auto duplicate = std::make_shared<std::promise<Response>>();
    auto cancellation = cancelled->get_future();
    auto collision = duplicate->get_future();
    // Run as one loop turn so neither the timer nor socket processing can mask a collision.
    loop->runInLoop([&transport, unanswered, cancelled, duplicate] {
        const auto id = transport.sendRequest(unanswered, [cancelled](Response result) {
            cancelled->set_value(std::move(result));
        });
        transport.sendRequest(unanswered, [duplicate](Response result) {
            duplicate->set_value(std::move(result));
        });
        transport.cancelRequest(id);
        transport.cancelRequest(id);
    });
    REQUIRE(collision.wait_for(5s) == std::future_status::ready);
    const auto rejected = collision.get();
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().kind == msf::SsoError::Kind::InvalidRequest);
    CHECK(rejected.error().message == "sso: duplicate in-flight sequence");
    REQUIRE(cancellation.wait_for(5s) == std::future_status::ready);
    const auto aborted = cancellation.get();
    REQUIRE_FALSE(aborted);
    CHECK(aborted.error().kind == msf::SsoError::Kind::Cancelled);
    CHECK(aborted.error().message == "sso: cancelled");

    unanswered.timeout = 40ms;
    auto expired = std::make_shared<std::promise<Response>>();
    auto expiry = expired->get_future();
    transport.sendRequest(unanswered, [expired](Response result) {
        expired->set_value(std::move(result));
    });
    REQUIRE(expiry.wait_for(5s) == std::future_status::ready);
    const auto timedOut = expiry.get();
    REQUIRE_FALSE(timedOut);
    CHECK(timedOut.error().kind == msf::SsoError::Kind::Timeout);
    CHECK(timedOut.error().message == "sso: request timed out (fixture.unanswered)");

    unanswered.command = "MessageSvc.PbSendMsg";
    unanswered.timeout = 0ms;
    auto completed = std::make_shared<std::promise<Response>>();
    auto completion = completed->get_future();
    transport.sendRequest(unanswered, [completed](Response result) {
        completed->set_value(std::move(result));
    });
    REQUIRE(completion.wait_for(5s) == std::future_status::ready);
    const auto reply = completion.get();
    REQUIRE(reply.has_value());
    CHECK(reply->sequence == sequence);
    CHECK(reply->command == unanswered.command);
    CHECK(server.sendMsgCount.load() == 1);
    CHECK(server.frameError() == "");
}
