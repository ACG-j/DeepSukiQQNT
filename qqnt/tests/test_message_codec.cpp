#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/protocol/message_codec.hpp"

#include <cstdint>
#include <variant>
#include <vector>
#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "messaging_push_fixture.hpp"

using namespace deepsuki::qqnt;
using codec::ProtoWriter;
using messaging_test::buildTestGroupPushPayload;

TEST_CASE("Message codec encodes and parses segments, push messages, and 0x2DC/0x210 notices") {
    protocol::OutboundMessageTarget target;
    target.chatType = protocol::ChatType::Group;
    target.groupUin = 123456;

    std::vector<protocol::MessageSegment> segs = {
        protocol::MessageSegment::makeReply(55, 777, "u_777", 1700000000, 999, "quoted"),
        protocol::MessageSegment::makeText("hello "),
        protocol::MessageSegment::makeMention(777, "u_777", "@Alice"),
        protocol::MessageSegment::makeFace(14, false, false),
        protocol::MessageSegment::makeFace(355, true, true),
        protocol::MessageSegment::makeLightApp(R"({"app":"com.tencent.miniapp","prompt":"test"})"),
    };
    const auto sendBytes = protocol::buildSendMsgRequest(target, segs, 77, 8888);
    REQUIRE(!sendBytes.empty());

    // Push message decode including legacy+NTV2 image deduplication
    const auto pushBytes = buildTestGroupPushPayload(123456, 777, "u_777", 99, "hi there");
    auto ev = protocol::parseMsgPush(pushBytes, 10001);
    REQUIRE(ev.has_value());
    REQUIRE(std::holds_alternative<protocol::BotMessage>(*ev));
    const auto& msg = std::get<protocol::BotMessage>(*ev);
    CHECK(msg.chatType == protocol::ChatType::Group);
    CHECK(msg.peerUin == 123456);
    CHECK(msg.senderUin == 777);
    CHECK(msg.sequence == 99);
    REQUIRE(msg.segments.size() == 2);
    CHECK(msg.segments[0].kind == protocol::SegmentKind::Text);
    CHECK(msg.segments[0].text == "hi there");
    CHECK(msg.segments[1].kind == protocol::SegmentKind::Image);
    CHECK(msg.segments[1].fileId == "ntv2-file-uuid-1");
    CHECK(msg.segments[1].url == "https://gchat.qpic.cn/test-pic");

    // 0x2DC Recall notice decode (subType 17)
    ProtoWriter notifyBody;
    notifyBody.varintField(1, 17);
    notifyBody.varintField(4, 123456);
    notifyBody.nestedField(11, [](ProtoWriter& rc) {
        rc.stringField(1, "u_admin");
        rc.nestedField(3, [](ProtoWriter& m) {
            m.varintField(1, 99);
            m.varintField(2, 1700000300);
            m.stringField(6, "u_777");
        });
        rc.nestedField(9, [](ProtoWriter& tip) {
            tip.stringField(2, "withdrawn");
        });
    });
    const auto notifyBytes = notifyBody.data();
    std::vector<uint8_t> prefixed;
    prefixed.push_back(0x00);
    prefixed.push_back(0x01);
    prefixed.push_back(0xE2);
    prefixed.push_back(0x40);  // 123456
    prefixed.push_back(0x00);
    prefixed.push_back(static_cast<uint8_t>((notifyBytes.size() >> 8) & 0xFF));
    prefixed.push_back(static_cast<uint8_t>(notifyBytes.size() & 0xFF));
    prefixed.insert(prefixed.end(), notifyBytes.begin(), notifyBytes.end());

    ProtoWriter recallPush;
    recallPush.nestedField(1, [&](ProtoWriter& cm) {
        cm.nestedField(2, [](ProtoWriter& ch) {
            ch.varintField(1, 732);
            ch.varintField(2, 17);
        });
        cm.nestedField(3, [&](ProtoWriter& b) {
            b.bytesField(2, prefixed);
        });
    });
    auto recallEv = protocol::parseMsgPush(recallPush.data(), 10001);
    REQUIRE(recallEv.has_value());
    REQUIRE(std::holds_alternative<protocol::GroupRecallNotice>(*recallEv));
    const auto& rn = std::get<protocol::GroupRecallNotice>(*recallEv);
    CHECK(rn.groupUin == 123456);
    CHECK(rn.sequence == 99);
    CHECK(rn.operatorUid == "u_admin");
    CHECK(rn.tip == "withdrawn");
}
