#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

import std;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.onebot11.forward_nodes;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.forward_sources;
import deepsuki.qqnt.runtime.media_pipeline;
import deepsuki.qqnt.runtime.outbound_types;

using namespace deepsuki::qqnt;

TEST_CASE("existing forward IDs prepare a card without looking up nodes", "[forward]") {
    auto parsed = onebot11::parseMessageJson(nlohmann::json::parse(
        R"({"type":"forward","data":{"id":"test-forward"}})"));
    REQUIRE(parsed);
    bool called = false;
    runtime::prepareOutboundSegments({}, protocol::ChatType::Group, 0, {}, std::move(*parsed), {},
        [&](auto result) {
            called = true;
            REQUIRE(result);
            REQUIRE(result->segments.size() == 1);
            CHECK(result->segments.front().fileId == "test-forward");
            CHECK(result->segments.front().preparedElems.size() == 1);
        });
    CHECK(called);
}

TEST_CASE("empty forwards fail before attempting upload", "[forward]") {
    protocol::MessageSegment empty;
    empty.kind = protocol::SegmentKind::Forward;
    bool called = false;
    runtime::prepareOutboundSegments({}, protocol::ChatType::Group, 0, {}, {empty}, {},
        [&](auto result) {
            called = true;
            REQUIRE_FALSE(result);
            CHECK(result.error() == "forward message has no nodes");
        });
    CHECK(called);
}

TEST_CASE("OneBot forward wrappers and nested inline nodes become typed segments", "[forward]") {
    const auto parsed = onebot11::parseForwardMessage(nlohmann::json::parse(R"([
        {"type":"node","data":{"uin":"17","name":"A","time":"42","content":[
            {"type":"node","data":{"user_id":18,"nickname":"B","content":[
                {"type":"image","data":{"file":"fixture.png"}}
            ]}}
        ]}},
        {"user_id":19,"uid":"test-uid","nickname":"C","content":"hello"}
    ])"));
    REQUIRE(parsed);
    REQUIRE(parsed->forwardNodes.size() == 2);
    CHECK(parsed->appPayload.empty());
    const auto& outer = parsed->forwardNodes.front();
    CHECK(outer.uin == 17);
    CHECK(outer.name == "A");
    CHECK(outer.time == 42);
    REQUIRE(outer.content.size() == 1);
    const auto& nested = outer.content.front();
    CHECK(nested.kind == protocol::SegmentKind::Forward);
    CHECK(nested.appPayload.empty());
    REQUIRE(nested.forwardNodes.size() == 1);
    const auto& inner = nested.forwardNodes.front();
    CHECK(inner.uin == 18);
    CHECK(inner.name == "B");
    REQUIRE(inner.content.size() == 1);
    CHECK(inner.content.front().kind == protocol::SegmentKind::Image);
    CHECK(inner.content.front().fileId == "fixture.png");
    const auto& bare = parsed->forwardNodes.back();
    CHECK(bare.uid == "test-uid");
    REQUIRE(bare.content.size() == 1);
    CHECK(bare.content.front().text == "hello");
}

TEST_CASE("forward references prefer cached content and keep inline fallback on miss", "[forward]") {
    auto parsed = onebot11::parseForwardMessage(nlohmann::json::parse(R"([
        {"id":"10","name":"override","content":"unused"},
        {"id":11,"uin":"17","content":"fallback"},
        {"id":12,"content":"empty cache"}
    ])"));
    REQUIRE(parsed);
    auto& nodes = parsed->forwardNodes;
    REQUIRE(nodes.size() == 3);
    const auto uploads = runtime::detail::resolveForwardSources(nodes, 17, "self",
        [](std::int64_t id) -> std::optional<runtime::CachedOutboundMessage> {
            if (id == 11) return std::nullopt;
            runtime::CachedOutboundMessage cached{99, "sender", "cached name", 123, {}};
            if (id == 10) cached.segments.push_back(protocol::MessageSegment::makeText("cached"));
            return cached;
        });
    CHECK(uploads == std::vector<std::size_t>{1, 2});
    CHECK(nodes[0].uin == 99);
    CHECK(nodes[0].uid == "sender");
    CHECK(nodes[0].name == "override");
    CHECK(nodes[0].time == 123);
    CHECK(nodes[0].content.at(0).text == "cached");
    CHECK(nodes[1].name == "17");
    CHECK(nodes[1].uid == "self");
    CHECK(nodes[1].content.at(0).text == "fallback");
    CHECK(nodes[2].name == "cached name");
    CHECK(nodes[2].content.at(0).text == "empty cache");
}

TEST_CASE("invalid forward nodes retain their send errors", "[forward]") {
    auto expectError = [](const char* input, const char* error) {
        const auto parsed = onebot11::parseForwardMessage(nlohmann::json::parse(input));
        REQUIRE_FALSE(parsed);
        CHECK(parsed.error() == error);
    };
    expectError("[]", "forward message has no nodes");
    expectError("[false]", "forward node must be an object");
    expectError(R"([{"user_id":"12x"}])", "invalid forward node user id");
    expectError(R"([{"uin":-1}])", "invalid forward node user id");
    expectError(R"([{"id":"9223372036854775808"}])", "invalid forward message id");
    expectError(R"([{"content":false}])", "'message' must be a string, segment object, or array");
    auto cq = onebot11::parseCqString("[CQ:node,id=bad]");
    auto decoded = onebot11::decodeForwardNodes(cq);
    REQUIRE_FALSE(decoded);
    CHECK(decoded.error() == "invalid forward message id");
}
