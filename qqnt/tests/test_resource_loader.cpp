#include "deepsuki/qqnt/net/resource_loader.hpp"
#include "deepsuki/qqnt/runtime/media_pipeline.hpp"

#include <catch2/catch_test_macros.hpp>
#include <trantor/net/EventLoopThread.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace deepsuki::qqnt;

TEST_CASE("resource base64 rejects malformed input and decodes long data") {
    auto decoded = net::decodeResourceBase64("SGVsbG8gV29ybGQ=");
    REQUIRE(decoded.has_value());
    CHECK(std::string(decoded->begin(), decoded->end()) == "Hello World");
    CHECK(net::decodeResourceBase64("TQ").value() == std::vector<std::uint8_t>{'M'});
    CHECK(net::decodeResourceBase64("TQ==\r\n").value() == std::vector<std::uint8_t>{'M'});
    CHECK_FALSE(net::decodeResourceBase64("T===").has_value());
    CHECK_FALSE(net::decodeResourceBase64("TQ=A").has_value());
    CHECK_FALSE(net::decodeResourceBase64("T").has_value());
    CHECK_FALSE(net::decodeResourceBase64("TR==").has_value());
    CHECK_FALSE(net::decodeResourceBase64(std::string("TQ") + char(0x80)).has_value());
    CHECK(net::decodeResourceBase64(std::string(4096, 'A'))->size() == 3072);
}

TEST_CASE("resource file reads are bounded and delivered through the event loop") {
    const auto path = std::filesystem::temp_directory_path() / "deepsuki-resource-loader-test";
    { std::ofstream out(path, std::ios::binary); out << "resource"; }
    trantor::EventLoopThread thread;
    thread.run();
    std::promise<net::ResourceResult> promise;
    auto future = promise.get_future();
    net::loadResource(thread.getLoop(), path.string(), [&promise](auto result) { promise.set_value(std::move(result)); });
    REQUIRE(future.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    auto result = future.get();
    REQUIRE(result.has_value());
    CHECK(std::string(result->begin(), result->end()) == "resource");
    std::filesystem::resize_file(path, 100U * 1024U * 1024U + 1);
    std::promise<net::ResourceResult> oversized;
    auto oversizedFuture = oversized.get_future();
    net::loadResource(thread.getLoop(), path.string(), [&oversized](auto value) { oversized.set_value(std::move(value)); });
    REQUIRE(oversizedFuture.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    auto failed = oversizedFuture.get();
    REQUIRE_FALSE(failed.has_value());
    CHECK(failed.error() == "resource exceeds 100 MiB");
    std::filesystem::remove(path);
}

TEST_CASE("resource work does not retain callbacks after event loop shutdown") {
    // The pool may still hold the file after the loop releases the callback.
    // Borrow a stable input rather than racing a Windows file deletion.
    const std::filesystem::path path{__FILE__};
    REQUIRE(std::filesystem::is_regular_file(path));
    auto token = std::make_shared<int>(42);
    std::weak_ptr<int> weak = token;
    {
        trantor::EventLoopThread thread;
        thread.run();
        net::loadResource(thread.getLoop(), path.string(), [token](auto) {});
        token.reset();
    }
    CHECK(weak.expired());
}

TEST_CASE("outbound preparation releases callback state after completion and failure") {
    for (bool invalid : {false, true}) {
        auto token = std::make_shared<int>(42);
        std::weak_ptr<int> weak = token;
        bool called = false;
        std::vector<protocol::MessageSegment> segments;
        if (invalid) { protocol::MessageSegment s; s.kind = protocol::SegmentKind::Dice; segments.push_back(s); }
        runtime::prepareOutboundSegments({}, protocol::ChatType::Group, 0, {}, std::move(segments), {},
            [token, &called](auto) { called = true; });
        token.reset();
        CHECK(called);
        CHECK(weak.expired());
    }
}
