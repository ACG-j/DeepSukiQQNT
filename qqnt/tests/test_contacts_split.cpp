#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/protocol/contact_services.hpp"
#include "wtlogin_hex_fixture.hpp"

using namespace deepsuki::qqnt::protocol;
using deepsuki::qqnt::wtlogin_fixture::fromHex;

TEST_CASE("Contact friend sync preserves packed keys and opaque pagination", "[contacts_split]") {
    const auto cookie = fromHex("00ff");
    // Full OIDB request, including a negative timestamp and the order of packed business keys.
    CHECK(buildFetchFriendsOidb(7, -2, cookie) == fromHex(
        "08d41f1001225510ac0218feffffffffffffffff0120072a0200ff300138ffffffff07"
        "8af10414080112100a0e6766a29c0182d601a99c01c59c018af10409080412050a03646566"
        "92f1040a8a6a8b6a856a846a806a9af10402d31f"));

    const auto page = parseFetchFriendsOidb(fromHex("08d41f100122140809120200ff1801b20609080212014b18032001"));
    REQUIRE(page.has_value());
    CHECK(page->seq == 9);
    CHECK(page->nextCookie == cookie);
    CHECK(page->isEnd);
    CHECK(page->friends.empty());
    REQUIRE(page->categories.size() == 1);
    CHECK(page->categories[0].id == 2);
    CHECK(page->categories[0].name == "K");
    CHECK(page->categories[0].memberCount == 3);
    CHECK(page->categories[0].sortId == 1);
}

TEST_CASE("Contact group metadata preserves selectors and 64-bit latest sequence", "[contacts_split]") {
    CHECK(buildFetchGroupsOidb() == fromHex(
        "08e51f100222720a700a560801100118012001280140014801500158016001680170017801"
        "800101880101900101980101a00101b00101b80101c00101c80101d00101d80101e00101e80101"
        "f00101f80101800201c8b80201d0b80201d8b802011210080110011801200128013001380140011a0428013001"));
    CHECK(buildFetchGroupExtraOidb(300, 5) == fromHex("088d111000220c0805120808ac021203b00101"));
    const auto extra = parseFetchGroupExtraOidb(fromHex("088d111000220e0a0c08ac021a07b0018180808010"));
    REQUIRE(extra.has_value());
    CHECK(extra->groupUin == 300);
    CHECK(extra->latestMessageSeq == 0x100000001ULL);
}

TEST_CASE("Contact roster backfills only members whose group ID was absent", "[contacts_split]") {
    const auto cookie = fromHex("00fe");
    CHECK(buildFetchGroupMembersOidb(300, cookie) == fromHex(
        "08e71f1003224208ac021005180222355001580160016801800101880101900101a00101a80101"
        "a00601a80601b00601b80601c00601c80601d00601d80601c00c01c80c017a0200fe"));
    // First member precedes the first group ID; the second is between two occurrences.
    const auto page = parseFetchGroupMembersOidb(fromHex(
        "08e71f1003221e12070a02200bd8060208ac0212070a02200cd8060708900318027a0200fe"));
    REQUIRE(page.has_value());
    CHECK(page->groupUin == 400);
    CHECK(page->memberCount == 2);
    CHECK(page->nextCookie == cookie);
    REQUIRE(page->members.size() == 2);
    CHECK(page->members[0].uin == 11);
    CHECK(page->members[0].groupUin == 400);
    CHECK(page->members[0].permission == GroupMemberPermission::Admin);
    CHECK(page->members[1].uin == 12);
    CHECK(page->members[1].groupUin == 300);
    CHECK(page->members[1].permission == GroupMemberPermission::Member);
}

TEST_CASE("Contact stranger lookup distinguishes UID from UIN on the wire", "[contacts_split]") {
    CHECK(buildFetchStrangerByUidOidb("u") == fromHex(
        "08e11f100222690a01751a0208651a0208661a0208671a0208681a0208691a02086b1a0408a29c01"
        "1a0408a39c011a0408a49c011a0408a69c011a0408a99c011a0408ab9c011a0408b09c011a0408b49c01"
        "1a0408b59c011a0408ba9c011a0408bf9c011a0408c59c011a040882d601"));
    CHECK(buildFetchStrangerByUinOidb(300) == fromHex(
        "08e11f1002226908ac021a0208651a0208661a0208671a0208681a0208691a02086b1a0408a29c01"
        "1a0408a39c011a0408a49c011a0408a69c011a0408a99c011a0408ab9c011a0408b09c011a0408b49c01"
        "1a0408b59c011a0408ba9c011a0408bf9c011a0408c59c011a040882d6016001"));
    const auto stranger = parseFetchStrangerOidb(fromHex("08e11f1002220e0a0c18ac02120712050867120172"));
    REQUIRE_FALSE(stranger.has_value());
    CHECK(stranger.error() == "Stranger nickname missing in 0xfe1_2 response");
}

TEST_CASE("Contact friend requests preserve direction and distinguish missing from empty", "[contacts_split]") {
    CHECK(buildFetchFriendRequestsOidb("S", 5) == fromHex("08cf0b100b221008011806220153300540026001b00101"));
    const auto requests = parseFetchFriendRequestsOidb(fromHex(
        "08cf0b100b222e1a2c3a140a0153120146180420ac022a014d320158a00101"
        "3a140a0153120146180420ac022a014d320158a00100"));
    REQUIRE(requests.has_value());
    REQUIRE(requests->size() == 2);
    CHECK((*requests)[0].initiatorUid == "S");
    CHECK((*requests)[0].targetUid == "F");
    CHECK((*requests)[0].timestamp == 300);
    CHECK((*requests)[0].message == "M");
    CHECK((*requests)[1].initiatorUid == "F");
    CHECK((*requests)[1].targetUid == "S");
    CHECK((*requests)[1].state == 4);
    CHECK((*requests)[1].source == "X");

    const auto empty = parseFetchFriendRequestsOidb(fromHex("08cf0b100b22021a00"));
    REQUIRE(empty.has_value());
    CHECK(empty->empty());
    const auto missing = parseFetchFriendRequestsOidb(fromHex("08cf0b100b2200"));
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == "Friend request list was not returned in 0x5cf_11");
}

TEST_CASE("Contact group notifications preserve filtered routing and explicit empty reason", "[contacts_split]") {
    CHECK(buildFetchGroupNotificationsOidb(3, 0, false) == fromHex("08c021100122020803"));
    CHECK(buildFetchGroupNotificationsOidb(3, 300, true) == fromHex("08c02110022205080310ac02"));
    CHECK(buildSetGroupNotificationOidb(300, 7, 8, GroupNotificationOperate::Reject, "") ==
          fromHex("08c8211001220d0802120908ac02100718082200"));
    const auto payload = fromHex("08c021100222230a1d08ac0210071804220208082a030a015432030a0149"
                                 "3a030a014f52014d0a021063");
    const auto list = parseFetchGroupNotificationsOidb(payload, true);
    REQUIRE(list.has_value());
    REQUIRE(list->size() == 2);
    CHECK((*list)[0].isFiltered);
    CHECK((*list)[0].sequence == 300);
    CHECK((*list)[0].kind == BotGroupNotificationKind::Kick);
    CHECK((*list)[0].subType == 7);
    CHECK((*list)[0].state == 4);
    CHECK((*list)[0].groupUin == 8);
    CHECK((*list)[0].targetUid == "T");
    CHECK((*list)[0].initiatorUid == "I");
    CHECK((*list)[0].operatorUid == "O");
    CHECK((*list)[0].comment == "M");
    CHECK((*list)[1].kind == BotGroupNotificationKind::Unknown);
    CHECK((*list)[1].subType == 99);
    const auto unfiltered = parseFetchGroupNotificationsOidb(payload, false);
    REQUIRE(unfiltered.has_value());
    REQUIRE(unfiltered->size() == 2);
    CHECK_FALSE((*unfiltered)[0].isFiltered);
}

TEST_CASE("Contact OIDB errors retain transport versus remote diagnostics", "[contacts_split]") {
    const auto malformed = parseFetchFriendsOidb(fromHex("220202"));
    REQUIRE_FALSE(malformed.has_value());
    CHECK(malformed.error() == "oidb: bad body");
    const auto result = parseFetchGroupNotificationsOidb(fromHex("08c021100218092a026e6f"), true);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == "OidbSvcTrpcTcp.0x10c0 failed with result 9: no");
    const auto noMessage = parseSetGroupNotificationOidb(fromHex("08c82110011809"));
    REQUIRE_FALSE(noMessage.has_value());
    CHECK(noMessage.error() == "OidbSvcTrpcTcp.0x10c8_1 failed with result 9");
}
