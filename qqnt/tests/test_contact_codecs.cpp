#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "deepsuki/qqnt/protocol/contact_services.hpp"
#include "deepsuki/qqnt/protocol/system_services.hpp"

using namespace deepsuki::qqnt;
using codec::ProtoWriter;

TEST_CASE("Contact OIDB codecs round-trip friends, groups, members, stranger, and notifications") {
    // 1. FetchFriends (0xfd4_1)
    auto reqFriends = protocol::buildFetchFriendsOidb(13, 0, {});
    auto envReqFriends = protocol::decodeOidb(reqFriends);
    REQUIRE(envReqFriends.has_value());
    CHECK(envReqFriends->command == 0xfd4);
    CHECK(envReqFriends->service == 1);

    ProtoWriter friendsBody;
    friendsBody.varintField(1, 9);
    friendsBody.boolField(3, true);
    friendsBody.nestedField(101, [](ProtoWriter& f) {
        f.stringField(1, "u_abc");
        f.varintField(2, 1);
        f.varintField(3, 555666);
        f.nestedField(10001, [](ProtoWriter& biz) {
            biz.varintField(1, 1);
            biz.nestedField(2, [](ProtoWriter& sub) {
                sub.nestedField(1, [](ProtoWriter& n) {
                    n.varintField(1, 20009);
                    n.varintField(2, 2);
                });
                sub.nestedField(1, [](ProtoWriter& n) {
                    n.varintField(1, 20037);
                    n.varintField(2, 21);
                });
                sub.nestedField(2, [](ProtoWriter& s) {
                    s.varintField(1, 20002);
                    s.stringField(2, "Sakura");
                });
                sub.nestedField(2, [](ProtoWriter& s) {
                    s.varintField(1, 103);
                    s.stringField(2, "MyRemark");
                });
            });
        });
    });
    friendsBody.nestedField(102, [](ProtoWriter& cat) {
        cat.varintField(1, 1);
        cat.stringField(2, "Friends");
        cat.varintField(3, 1);
        cat.varintField(4, 0);
    });
    auto parsedFriends = protocol::parseFetchFriendsOidb(
        protocol::encodeOidb(0xfd4, 1, friendsBody.data()));
    REQUIRE(parsedFriends.has_value());
    REQUIRE(parsedFriends->friends.size() == 1);
    CHECK(parsedFriends->friends[0].uin == 555666);
    CHECK(parsedFriends->friends[0].uid == "u_abc");
    CHECK(parsedFriends->friends[0].nickname == "Sakura");
    CHECK(parsedFriends->friends[0].remark == "MyRemark");
    CHECK(parsedFriends->friends[0].gender == protocol::BotGender::Female);
    CHECK(parsedFriends->friends[0].age == 21);
    REQUIRE(parsedFriends->categories.size() == 1);
    CHECK(parsedFriends->categories[0].name == "Friends");

    // 2. FetchGroups (0xfe5_2) + FetchGroupMembers (0xfe7_3)
    CHECK(protocol::decodeOidb(protocol::buildFetchGroupsOidb())->command == 0xfe5);
    ProtoWriter grpBody;
    grpBody.nestedField(2, [](ProtoWriter& g) {
        g.varintField(3, 999888);
        g.nestedField(4, [](ProtoWriter& info) {
            info.nestedField(1, [](ProtoWriter& owner) {
                owner.stringField(2, "u_owner");
            });
            info.varintField(3, 500);
            info.varintField(4, 42);
            info.stringField(5, "DevGroup");
        });
        g.nestedField(5, [](ProtoWriter& custom) {
            custom.varintField(5, 321);
        });
    });
    auto parsedGroups = protocol::parseFetchGroupsOidb(
        protocol::encodeOidb(0xfe5, 2, grpBody.data()));
    REQUIRE(parsedGroups.has_value());
    REQUIRE(parsedGroups->size() == 1);
    CHECK((*parsedGroups)[0].groupUin == 999888);
    CHECK((*parsedGroups)[0].groupName == "DevGroup");
    CHECK((*parsedGroups)[0].memberCount == 42);
    CHECK((*parsedGroups)[0].latestMessageSeq == 321);

    ProtoWriter memBody;
    memBody.varintField(1, 999888);
    memBody.nestedField(2, [](ProtoWriter& m) {
        m.nestedField(1, [](ProtoWriter& id) {
            id.stringField(2, "u_owner");
            id.varintField(4, 111222);
        });
        m.stringField(10, "Leader");
        m.nestedField(11, [](ProtoWriter& c) { c.stringField(2, "AdminCard"); });
        m.nestedField(12, [](ProtoWriter& l) { l.varintField(2, 18); });
        m.varintField(107, 1);
    });
    auto parsedMembers = protocol::parseFetchGroupMembersOidb(
        protocol::encodeOidb(0xfe7, 3, memBody.data()));
    REQUIRE(parsedMembers.has_value());
    REQUIRE(parsedMembers->members.size() == 1);
    CHECK(parsedMembers->members[0].uin == 111222);
    CHECK(parsedMembers->members[0].card == "AdminCard");
    CHECK(parsedMembers->members[0].level == 18);
    CHECK(parsedMembers->members[0].permission == protocol::GroupMemberPermission::Owner);

    // 3. FetchStranger (0xfe1_2)
    auto strangerReq = protocol::decodeOidb(protocol::buildFetchStrangerByUinOidb(777888));
    REQUIRE(strangerReq.has_value());
    CHECK(strangerReq->reserved == 1);

    ProtoWriter strBody;
    strBody.nestedField(1, [](ProtoWriter& b) {
        b.varintField(3, 777888);
        b.nestedField(2, [](ProtoWriter& props) {
            props.nestedField(1, [](ProtoWriter& n) {
                n.varintField(1, 20009);
                n.varintField(2, 1);
            });
            props.nestedField(2, [](ProtoWriter& s) {
                s.varintField(1, 20002);
                s.stringField(2, "StrangerNick");
            });
        });
    });
    auto parsedStranger = protocol::parseFetchStrangerOidb(
        protocol::encodeOidb(0xfe1, 2, strBody.data()));
    REQUIRE(parsedStranger.has_value());
    CHECK(parsedStranger->uin == 777888);
    CHECK(parsedStranger->nickname == "StrangerNick");
    CHECK(parsedStranger->gender == protocol::BotGender::Male);
}
