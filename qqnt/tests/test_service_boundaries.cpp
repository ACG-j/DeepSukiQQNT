#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <vector>

import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.group_operations;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.oidb;

namespace protocol = deepsuki::qqnt::protocol;
using deepsuki::qqnt::codec::ProtoWriter;
using Bytes = std::vector<std::uint8_t>;

TEST_CASE("OIDB preserves the payload, reserved field and wire errors", "[oidb]") {
    const Bytes body{0x08, 0x01};
    const Bytes wire{0x08, 0x81, 0x01, 0x10, 0x02, 0x22, 0x02, 0x08, 0x01, 0x60, 0x03};
    REQUIRE(protocol::encodeOidb(129, 2, body, 3) == wire);
    const auto decoded = protocol::decodeOidb(wire);
    REQUIRE(decoded);
    CHECK(decoded->body == body);
    CHECK(decoded->reserved == 3);
    const auto invalid = protocol::decodeOidb(Bytes{0x0a, 0x00});
    REQUIRE_FALSE(invalid);
    CHECK(invalid.error() == "oidb: bad command");
}

TEST_CASE("Highway session distinguishes missing replies and reads fixed32 addresses", "[highway]") {
    const auto empty = protocol::parseHighwaySessionResp({}, 42);
    REQUIRE_FALSE(empty);
    CHECK(empty.error() == "Empty HttpConn.0x6ff_501 response");
    const auto missing = protocol::parseHighwaySessionResp(Bytes{0x08, 0x01}, 42);
    REQUIRE_FALSE(missing);
    CHECK(missing.error() == "Missing field 1281 in HttpConn.0x6ff_501 response");

    const Bytes reply{0x8a, 0x50, 13, 0x1a, 11, 0x08, 5, 0x12, 7, 0x15, 192, 0, 2, 1, 0x18, 80};
    const auto parsed = protocol::parseHighwaySessionResp(reply, 42);
    REQUIRE(parsed);
    const auto& urls = parsed->serversByServiceType.at(5);
    REQUIRE(urls.size() == 1);
    CHECK(urls.front() == "192.0.2.1:80/cgi-bin/httpconn?htcmd=0x6FF0087&uin=42");
}

TEST_CASE("Group/social OIDB operations and Highway session encode/decode round-trip") {
    CHECK(protocol::decodeOidb(protocol::buildGroupMuteGlobalOidb(100, true))->command == 0x89a);
    CHECK(protocol::decodeOidb(protocol::buildGroupMuteMemberOidb(100, "u_1", 60))->command == 0x1253);
    CHECK(protocol::decodeOidb(protocol::buildGroupKickMemberOidb(100, "u_1", true, "spam"))->command == 0x8a0);
    CHECK(protocol::decodeOidb(protocol::buildGroupRenameOidb(100, "NewName"))->service == 15);
    CHECK(protocol::decodeOidb(protocol::buildGroupMemberCardOidb(100, "u_1", "Card"))->service == 3);
    CHECK(protocol::decodeOidb(protocol::buildGroupSpecialTitleOidb(100, "u_1", "VIP"))->service == 2);
    CHECK(protocol::decodeOidb(protocol::buildGroupQuitOidb(100))->command == 0x1097);
    CHECK(protocol::decodeOidb(protocol::buildGroupTransferOidb(100, 1, 2))->command == 0x89e);
    CHECK(protocol::decodeOidb(protocol::buildGroupRemarkOidb(100, "Remark"))->command == 0xf16);
    CHECK(protocol::decodeOidb(protocol::buildNudgeOidb(100, 200, true))->command == 0xed3);
    CHECK(protocol::decodeOidb(protocol::buildGroupReactionOidb(100, 5, "14", true))->command == 0x9082);
    CHECK(protocol::decodeOidb(protocol::buildPinGroupOidb(100, true, 1700000000))->service == 1);
    CHECK(protocol::decodeOidb(protocol::buildPinFriendOidb("u_1", false, 0))->service == 18);

    // ClockIn response parse
    ProtoWriter eb7;
    eb7.nestedField(2, [](ProtoWriter& write) {
        write.nestedField(1, [](ProtoWriter& ret) { ret.varintField(1, 0); }, true);
        write.nestedField(2, [](ProtoWriter& done) {
            done.stringField(1, "SignedIn");
            done.stringField(2, "3 days");
            done.stringField(3, "Rank 1");
            done.stringField(3, "1700000500");
            done.stringField(4, "https://qun.qq.com");
        });
    });
    auto clk = protocol::parseGroupClockInOidb(protocol::encodeOidb(0xeb7, 1, eb7.data()));
    REQUIRE(clk.has_value());
    CHECK(clk->isSuccess);
    CHECK(clk->title == "SignedIn");
    CHECK(clk->clockInTime == 1700000500);
}
