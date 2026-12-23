#include <cstdint>
#include <catch2/catch_test_macros.hpp>

import std;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;

using namespace deepsuki::qqnt;

namespace {

constexpr uint64_t kGroup = 30003;
constexpr uint64_t kUser = 20001;
constexpr uint64_t kSequence = 42;
constexpr std::string_view kOffline = "BotSession is not online";

template <typename Invoke>
void expectError(std::string_view action, std::string_view error, Invoke invoke) {
    INFO(action);
    int calls = 0;
    invoke([&](auto result) {
        ++calls;
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error() == error);
    });
    CHECK(calls == 1);
}

}  // namespace

TEST_CASE("BotClient group management rejects offline requests once", "[bot_client][actions]") {
    runtime::BotClient client(nullptr);
    expectError("muteGroupGlobal", kOffline, [&](auto cb) {
        client.muteGroupGlobal(kGroup, true, cb);
    });
    expectError("renameGroup", kOffline, [&](auto cb) {
        client.renameGroup(kGroup, "Fixture group", cb);
    });
    expectError("transferGroupOwner", kOffline, [&](auto cb) {
        client.transferGroupOwner(kGroup, kUser, cb);
    });
    expectError("groupClockIn", kOffline, [&](auto cb) {
        client.groupClockIn(kGroup, cb);
    });
    expectError("setGroupNotification", kOffline, [&](auto cb) {
        client.setGroupNotification(kSequence, 1, kGroup,
                                    protocol::GroupNotificationOperate::Reject, "Fixture reason", cb);
    });
}

TEST_CASE("BotClient member actions distinguish failed UID lookup from offline dispatch", "[bot_client][actions]") {
    runtime::BotClient client(nullptr);
    std::string_view error = "Cannot resolve UID for member 20001";
    SECTION("member UID is unavailable") {}
    SECTION("member UID is known") {
        client.contacts().learnIdentity(kUser, "u_fixture_member");
        error = kOffline;
    }

    expectError("muteGroupMember", error, [&](auto cb) {
        client.muteGroupMember(kGroup, kUser, 60, cb);
    });
    expectError("kickGroupMember", error, [&](auto cb) {
        client.kickGroupMember(kGroup, kUser, false, "Fixture reason", cb);
    });
    expectError("setGroupMemberCard", error, [&](auto cb) {
        client.setGroupMemberCard(kGroup, kUser, "Fixture card", cb);
    });
    expectError("setGroupMemberSpecialTitle", error, [&](auto cb) {
        client.setGroupMemberSpecialTitle(kGroup, kUser, "Fixture title", cb);
    });
    expectError("setGroupAdmin", error, [&](auto cb) {
        client.setGroupAdmin(kGroup, kUser, true, cb);
    });
}

TEST_CASE("BotClient friend actions distinguish failed UID lookup from offline dispatch", "[bot_client][actions]") {
    runtime::BotClient client(nullptr);
    std::string_view userError = "Cannot resolve UID for user 20001";
    std::string_view pinError = "Cannot resolve UID for friend 20001";
    SECTION("friend UID is unavailable") {}
    SECTION("friend UID is known") {
        client.contacts().learnIdentity(kUser, "u_fixture_friend");
        userError = pinError = kOffline;
    }

    expectError("deleteFriend", userError, [&](auto cb) {
        client.deleteFriend(kUser, false, cb);
    });
    expectError("sendFriendLike", userError, [&](auto cb) {
        client.sendFriendLike(kUser, 3, cb);
    });
    expectError("setPinFriend", pinError, [&](auto cb) {
        client.setPinFriend(kUser, true, cb);
    });
}

TEST_CASE("BotClient social actions preserve validation errors before offline dispatch", "[bot_client][actions]") {
    runtime::BotClient client(nullptr);
    expectError("empty friend request UID", "Friend request uid is empty", [&](auto cb) {
        client.setFriendRequest("", true, cb);
    });
    expectError("valid friend request UID", kOffline, [&](auto cb) {
        client.setFriendRequest("u_fixture_friend", true, cb);
    });
    expectError("sendNudge", kOffline, [&](auto cb) {
        client.sendNudge(kGroup, kUser, true, cb);
    });

    protocol::RecallNudgeRequest nudge;
    nudge.group = true;
    nudge.peerUin = kGroup;
    nudge.sequence = kSequence;
    expectError("recallNudge without message UID",
                "poke recall needs the original message sequence and message uid", [&](auto cb) {
        client.recallNudge(nudge, cb);
    });
    nudge.messageUid = 1234;
    expectError("recallNudge with message UID", kOffline, [&](auto cb) {
        client.recallNudge(nudge, cb);
    });
}

TEST_CASE("BotClient group history and recall complete once when offline", "[bot_client][actions]") {
    runtime::BotClient client(nullptr);
    expectError("getGroupHistory", kOffline, [&](auto cb) {
        client.getGroupHistory(kGroup, 40, kSequence, cb);
    });
    expectError("recallGroupMessage", kOffline, [&](auto cb) {
        client.recallGroupMessage(kGroup, kSequence, cb);
    });
    expectError("setEssenceMessage", kOffline, [&](auto cb) {
        client.setEssenceMessage(kGroup, kSequence, 123, true, cb);
    });
}

TEST_CASE("BotClient private history and recall require a UID before dispatch", "[bot_client][actions]") {
    runtime::BotClient client(nullptr);
    std::string_view historyError = "Cannot get C2C history: UID unavailable for UIN 20001";
    std::string_view roamError = "Cannot get roam history: UID unavailable for UIN 20001";
    std::string_view recallError = "Cannot recall C2C message: UID unavailable for UIN 20001";
    SECTION("peer UID is unavailable") {}
    SECTION("peer UID is known") {
        client.contacts().learnIdentity(kUser, "u_fixture_peer");
        historyError = roamError = recallError = kOffline;
    }

    expectError("getC2CHistory", historyError, [&](auto cb) {
        client.getC2CHistory(kUser, 40, kSequence, cb);
    });
    expectError("getRoamHistory", roamError, [&](auto cb) {
        client.getRoamHistory(kUser, 1700000000, 5, cb);
    });
    expectError("recallPrivateMessage", recallError, [&](auto cb) {
        client.recallPrivateMessage(kUser, kSequence, 123, 1700000000, 41, cb);
    });
}

TEST_CASE("BotClient RKey cache routes images by chat type and retains the other key on refresh",
          "[bot_client][actions][rkey]") {
    runtime::BotClient client(nullptr);
    constexpr std::string_view fileId = "fixture-image";
    const std::string groupUrl = "https://multimedia.nt.qq.com.cn/download?appid=1407&fileid=fixture-image&rkey=";
    const std::string privateUrl = "https://multimedia.nt.qq.com.cn/download?appid=1406&fileid=fixture-image&rkey=";

    CHECK_FALSE(client.hasFreshRKeys());
    CHECK(client.imageDownloadUrl(fileId, true).empty());
    CHECK(client.imageDownloadUrl(fileId, false).empty());
    client.rememberRKeys({{"", 20, 600}});
    CHECK_FALSE(client.hasFreshRKeys());

    SECTION("group key only falls back for private images") {
        client.rememberRKeys({{"fixture-group", 20, 600}});
        REQUIRE(client.hasFreshRKeys());
        CHECK(client.imageDownloadUrl(fileId, true) == groupUrl + "fixture-group");
        CHECK(client.imageDownloadUrl(fileId, false) == privateUrl + "fixture-group");
    }
    SECTION("private key only falls back for group images") {
        client.rememberRKeys({{"fixture-private", 10, 600}});
        REQUIRE(client.hasFreshRKeys());
        CHECK(client.imageDownloadUrl(fileId, true) == groupUrl + "fixture-private");
        CHECK(client.imageDownloadUrl(fileId, false) == privateUrl + "fixture-private");
    }
    SECTION("an untyped key serves both routes with the default TTL") {
        client.rememberRKeys({{"fixture-untyped", 0, 0}});
        REQUIRE(client.hasFreshRKeys());
        CHECK(client.imageDownloadUrl(fileId, true) == groupUrl + "fixture-untyped");
        CHECK(client.imageDownloadUrl(fileId, false) == privateUrl + "fixture-untyped");
    }
    SECTION("typed keys take precedence and partial updates preserve the other route") {
        client.rememberRKeys({{"fixture-untyped", 0, 600},
                              {"fixture-private", 10, 600},
                              {"fixture-group", 20, 600}});
        REQUIRE(client.hasFreshRKeys());
        CHECK(client.imageDownloadUrl(fileId, true) == groupUrl + "fixture-group");
        CHECK(client.imageDownloadUrl(fileId, false) == privateUrl + "fixture-private");

        client.rememberRKeys({{"fixture-new-group", 20, 600}, {"", 10, 600}});
        CHECK(client.hasFreshRKeys());
        CHECK(client.imageDownloadUrl(fileId, true) == groupUrl + "fixture-new-group");
        CHECK(client.imageDownloadUrl(fileId, false) == privateUrl + "fixture-private");

        client.rememberRKeys({{"fixture-new-private", 10, 600}});
        CHECK(client.imageDownloadUrl(fileId, true) == groupUrl + "fixture-new-group");
        CHECK(client.imageDownloadUrl(fileId, false) == privateUrl + "fixture-new-private");
    }
}

TEST_CASE("BotClient offline image resolution preserves the original URL and reports RKey fetch failure",
          "[bot_client][actions][rkey]") {
    runtime::BotClient client(nullptr);
    client.rememberRKeys({{"fixture-group", 20, 600}});
    const auto cachedUrl = client.imageDownloadUrl("fixture-image", true);
    REQUIRE_FALSE(cachedUrl.empty());
    expectError("fetchRKeys", kOffline, [&](auto cb) {
        client.fetchRKeys(cb);
    });
    CHECK(client.hasFreshRKeys());
    CHECK(client.imageDownloadUrl("fixture-image", true) == cachedUrl);

    protocol::MessageSegment image;
    image.kind = protocol::SegmentKind::Image;
    image.fileId = "fixture-image";
    image.url = "https://fixture.invalid/image";
    image.ntv2IndexNode = {0x01, 0x02};
    int calls = 0;
    client.resolveImageDownloadUrl(true, kGroup, image, [&](std::string url) {
        ++calls;
        CHECK(url == image.url);
    });
    CHECK(calls == 1);

    CHECK(client.flashSaveDir().empty());
    client.setFlashSaveDir("flash_images");
    CHECK(client.flashSaveDir() == "flash_images");
    client.setFlashSaveDir("");
    CHECK(client.flashSaveDir().empty());
}
