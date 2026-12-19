#include <cstdint>
#include <initializer_list>
#include <catch2/catch_test_macros.hpp>

import std;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;

using namespace deepsuki::qqnt;

namespace {

// A BotClient without a session takes the offline path synchronously. No event
// loop, sockets, login credentials or timing assumptions about a server are needed.
template <typename T, typename Invoke>
std::expected<T, std::string> immediateResult(Invoke invoke) {
    std::optional<std::expected<T, std::string>> result;
    invoke([&](std::expected<T, std::string> value) {
        REQUIRE_FALSE(result.has_value());
        result.emplace(std::move(value));
    });
    REQUIRE(result.has_value());
    return std::move(*result);
}

template <typename T>
void checkOffline(const std::expected<T, std::string>& result) {
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == "BotSession is not online");
}

template <typename Entry, typename Fetch, typename Seed, typename CheckEntry>
void checkListCache(Fetch fetch, Seed seed, CheckEntry checkEntry) {
    const auto request = [&](bool forceRefresh) {
        return immediateResult<std::vector<Entry>>([&](auto callback) {
            fetch(forceRefresh, std::move(callback));
        });
    };
    checkOffline(request(false));
    checkOffline(request(true));

    // An explicitly loaded empty list is a cache hit, not a cache miss.
    for (bool populated : {false, true}) {
        CAPTURE(populated);
        seed(populated);
        for (bool forceRefresh : {false, true, false}) {
            CAPTURE(forceRefresh);
            auto result = request(forceRefresh);
            if (forceRefresh) {
                checkOffline(result);
                continue;
            }
            REQUIRE(result.has_value());
            REQUIRE(result->size() == (populated ? 1u : 0u));
            if (populated) {
                checkEntry(result->front());
            }
            // The callback receives a copy; changing it must not mutate the cache.
            result->clear();
        }
    }
}

protocol::BotMessage sampleMessage(protocol::ChatType chatType, uint64_t peer, uint64_t sequence) {
    protocol::BotMessage message;
    message.chatType = chatType;
    message.peerUin = peer;
    message.peerUid = "u_fixture_peer";
    message.senderUin = 20001;
    message.senderUid = "u_fixture_sender";
    message.senderName = "Fixture sender";
    message.sequence = sequence;
    message.clientSequence = 81;
    message.random = 123456;
    message.timestamp = 1700000000;
    message.messageUid = 987654321;
    message.segments = {protocol::MessageSegment::makeText("original")};
    return message;
}

}  // namespace

TEST_CASE("BotClient serves loaded contact lists offline but rejects forced refresh", "[bot_client][cache]") {
    runtime::BotClient client(nullptr);
    auto& cache = client.contacts();

    SECTION("friends") {
        const protocol::BotFriend friendEntry{.uin = 20001, .uid = "u_fixture_friend", .nickname = "Friend"};
        checkListCache<protocol::BotFriend>(
            [&](bool force, auto callback) { client.fetchFriends(force, std::move(callback)); },
            [&](bool populated) {
                cache.setFriends(populated ? std::vector{friendEntry} : std::vector<protocol::BotFriend>{},
                                 {{7, "Fixture category", 1, 0}});
            },
            [&](const protocol::BotFriend& entry) {
                CHECK(entry.uin == friendEntry.uin);
                CHECK(entry.uid == friendEntry.uid);
                CHECK(entry.nickname == friendEntry.nickname);
            });
        REQUIRE(cache.friendCategories().size() == 1);
        CHECK(cache.friendCategories().front().id == 7);
    }

    SECTION("groups") {
        const protocol::BotGroup group{.groupUin = 30001, .groupName = "Fixture group"};
        checkListCache<protocol::BotGroup>(
            [&](bool force, auto callback) { client.fetchGroups(force, std::move(callback)); },
            [&](bool populated) {
                cache.setGroups(populated ? std::vector{group} : std::vector<protocol::BotGroup>{});
            },
            [&](const protocol::BotGroup& entry) {
                CHECK(entry.groupUin == group.groupUin);
                CHECK(entry.groupName == group.groupName);
            });
    }

    SECTION("group members are cached separately for each group") {
        const protocol::BotGroupMember member{
            .groupUin = 30001, .uin = 20001, .uid = "u_fixture_member", .card = "Fixture card"};
        checkListCache<protocol::BotGroupMember>(
            [&](bool force, auto callback) { client.fetchGroupMembers(30001, force, std::move(callback)); },
            [&](bool populated) {
                cache.setGroupMembers(30001, populated ? std::vector{member} : std::vector<protocol::BotGroupMember>{});
            },
            [&](const protocol::BotGroupMember& entry) {
                CHECK(entry.groupUin == member.groupUin);
                CHECK(entry.uin == member.uin);
                CHECK(entry.card == member.card);
            });
        checkOffline(immediateResult<std::vector<protocol::BotGroupMember>>([&](auto callback) {
            client.fetchGroupMembers(30002, false, std::move(callback));
        }));
        CHECK_FALSE(cache.hasGroupMembers(30002));
        CHECK(cache.hasGroupMembers(30001));
    }
}

TEST_CASE("BotClient contact cache learns identities, replaces snapshots and clears state", "[bot_client][cache]") {
    runtime::BotClient client(nullptr);
    auto& cache = client.contacts();
    CHECK_FALSE(cache.hasFriends());
    CHECK_FALSE(cache.hasGroups());
    CHECK_FALSE(cache.hasGroupMembers(30001));
    cache.learnIdentity(20001, "u_fixture_learned");
    cache.learnIdentity(0, "u_fixture_invalid");
    cache.learnIdentity(20005, "");
    cache.setFriends({{.uin = 20002, .uid = "u_fixture_friend", .nickname = "Friend"}},
                     {{7, "Fixture category", 1, 0}});
    cache.setGroups({{.groupUin = 30001, .groupName = "Group"}});
    cache.setGroupMembers(30001, {{.groupUin = 30001, .uin = 20003, .uid = "u_fixture_member", .card = "First"}});
    cache.setGroupMembers(30002, {{.groupUin = 30002, .uin = 20003, .uid = "u_fixture_member", .card = "Second"}});
    cache.setStranger({.uin = 20004, .uid = "u_fixture_stranger", .nickname = "Stranger"});
    cache.setStranger({.uid = "u_fixture_invalid"});

    const auto& view = std::as_const(client).contacts();
    for (const auto& [uin, uid] : std::vector<std::pair<uint64_t, std::string>>{
             {20001, "u_fixture_learned"}, {20002, "u_fixture_friend"},
             {20003, "u_fixture_member"}, {20004, "u_fixture_stranger"}}) {
        CAPTURE(uin, uid);
        CHECK(view.resolveUid(uin) == uid);
        CHECK(view.resolveUin(uid) == uin);
    }
    CHECK(view.resolveUin("u_fixture_invalid") == 0);
    CHECK(view.resolveUin("") == 0);
    CHECK(view.resolveUid(0).empty());
    CHECK(view.resolveUid(20005).empty());
    CHECK_FALSE(view.findStranger(0).has_value());
    REQUIRE(view.findFriend(20002).has_value());
    CHECK(view.findFriend(20002)->nickname == "Friend");
    REQUIRE(view.findGroup(30001).has_value());
    CHECK(view.findGroup(30001)->groupName == "Group");
    REQUIRE(view.findGroupMember(30001, 20003).has_value());
    CHECK(view.findGroupMember(30001, 20003)->card == "First");
    REQUIRE(view.findStranger(20004).has_value());
    CHECK(view.findStranger(20004)->nickname == "Stranger");
    // Unlike the list fetches, fetchStranger always dispatches a request.
    checkOffline(immediateResult<protocol::BotStranger>([&](auto callback) {
        client.fetchStranger(20004, std::move(callback));
    }));
    REQUIRE(view.findStranger(20004).has_value());
    CHECK(view.findStranger(20004)->nickname == "Stranger");

    cache.setFriends({}, {});
    cache.setGroups({});
    cache.setGroupMembers(30001, {});
    CHECK(view.hasFriends());
    CHECK(view.hasGroups());
    CHECK(view.hasGroupMembers(30001));
    CHECK_FALSE(view.findFriend(20002).has_value());
    CHECK_FALSE(view.findGroup(30001).has_value());
    CHECK_FALSE(view.findGroupMember(30001, 20003).has_value());
    REQUIRE(view.findGroupMember(30002, 20003).has_value());
    CHECK(view.findGroupMember(30002, 20003)->card == "Second");
    CHECK(view.friendCategories().empty());
    // Replacing contact lists does not discard previously learned identities.
    CHECK(view.resolveUin("u_fixture_friend") == 20002);
    CHECK(view.resolveUid(20003) == "u_fixture_member");

    // Repopulate lists so clear must remove both data and loaded flags.
    cache.setFriends({{.uin = 20002, .uid = "u_fixture_friend"}}, {{8, "Another category", 1, 0}});
    cache.setGroups({{.groupUin = 30001}});
    cache.clear();
    CHECK_FALSE(view.hasFriends());
    CHECK_FALSE(view.hasGroups());
    CHECK_FALSE(view.hasGroupMembers(30001));
    CHECK_FALSE(view.hasGroupMembers(30002));
    CHECK(view.friends().empty());
    CHECK(view.friendCategories().empty());
    CHECK(view.groups().empty());
    CHECK(view.groupMembers(30002).empty());
    CHECK_FALSE(view.findStranger(20004).has_value());
    CHECK(view.resolveUin("u_fixture_learned") == 0);
    CHECK(view.resolveUin("u_fixture_friend") == 0);
    CHECK(view.resolveUid(20003).empty());
    CHECK(view.resolveUid(20004).empty());
    checkOffline(immediateResult<std::vector<protocol::BotFriend>>([&](auto callback) {
        client.fetchFriends(false, std::move(callback));
    }));
}

TEST_CASE("BotClient message IDs deduplicate only complete conversation sequence keys", "[bot_client][cache]") {
    runtime::BotClient client(nullptr);
    auto& store = client.messageStore();
    const auto message = sampleMessage(protocol::ChatType::Group, 30001, 42);
    const auto id = store.record(message);
    auto replay = message;
    replay.senderName = "Changed sender";
    replay.segments = {protocol::MessageSegment::makeText("changed")};
    CHECK(store.record(replay) == id);

    const auto& view = std::as_const(client).messageStore();
    REQUIRE(view.findIdBySeq(message.chatType, message.peerUin, message.sequence) == id);
    const auto record = view.findById(id);
    REQUIRE(record.has_value());
    CHECK(record->messageId == id);
    CHECK(record->chatType == message.chatType);
    CHECK(record->peerUin == message.peerUin);
    CHECK(record->peerUid == message.peerUid);
    CHECK(record->senderUin == message.senderUin);
    CHECK(record->senderUid == message.senderUid);
    CHECK(record->senderName == message.senderName);
    CHECK(record->sequence == message.sequence);
    CHECK(record->clientSequence == message.clientSequence);
    CHECK(record->random == message.random);
    CHECK(record->timestamp == message.timestamp);
    CHECK(record->qqMsgUid == message.messageUid);
    REQUIRE(record->segments.size() == 1);
    CHECK(record->segments.front().text == "original");
    CHECK_FALSE(record->recalled);

    auto lastId = id;
    for (const auto& other : {sampleMessage(protocol::ChatType::Private, 30001, 42),
                             sampleMessage(protocol::ChatType::Temp, 30001, 42),
                             sampleMessage(protocol::ChatType::Group, 30002, 42),
                             sampleMessage(protocol::ChatType::Group, 30001, 43)}) {
        const auto otherId = store.record(other);
        CHECK(otherId > lastId);
        lastId = otherId;
        CHECK(view.findIdBySeq(other.chatType, other.peerUin, other.sequence) == otherId);
    }
    CHECK(view.findIdBySeq(message.chatType, message.peerUin, message.sequence) == id);
    for (const auto& incomplete : {sampleMessage(protocol::ChatType::Group, 30001, 0),
                                  sampleMessage(protocol::ChatType::Group, 0, 42)}) {
        const auto first = store.record(incomplete);
        const auto second = store.record(incomplete);
        CHECK(first != second);
        CHECK(view.findById(first).has_value());
        CHECK(view.findById(second).has_value());
        CHECK_FALSE(view.findIdBySeq(incomplete.chatType, incomplete.peerUin, incomplete.sequence).has_value());
    }
}

TEST_CASE("BotClient bounded history evicts in insertion order and removes lookup indexes", "[bot_client][cache]") {
    runtime::BotClient client(nullptr, 2);
    auto& store = client.messageStore();
    auto first = sampleMessage(protocol::ChatType::Group, 30001, 1);
    first.segments.push_back(protocol::MessageSegment::makeImageRef("fixture-evicted-image"));
    const auto second = sampleMessage(protocol::ChatType::Group, 30001, 2);
    const auto third = sampleMessage(protocol::ChatType::Group, 30001, 3);
    const auto firstId = store.record(first);
    const auto secondId = store.record(second);
    REQUIRE(store.findImage("fixture-evicted-image").has_value());
    CHECK(store.record(first) == firstId);  // Replay does not consume a slot or refresh eviction order.
    CHECK(store.findById(secondId).has_value());
    const auto thirdId = store.record(third);
    CHECK_FALSE(store.findById(firstId).has_value());
    CHECK_FALSE(store.findIdBySeq(first.chatType, first.peerUin, first.sequence).has_value());
    CHECK_FALSE(store.findImage("fixture-evicted-image").has_value());
    CHECK(store.findIdBySeq(second.chatType, second.peerUin, second.sequence) == secondId);
    CHECK(store.findById(thirdId).has_value());

    const auto newId = store.record(first);
    CHECK(newId > thirdId);
    CHECK_FALSE(store.findById(secondId).has_value());
    CHECK_FALSE(store.findIdBySeq(second.chatType, second.peerUin, second.sequence).has_value());
    CHECK(store.findIdBySeq(first.chatType, first.peerUin, first.sequence) == newId);
    CHECK(store.findImage("fixture-evicted-image").has_value());

    store.clear();
    CHECK_FALSE(store.findById(newId).has_value());
    CHECK_FALSE(store.findById(thirdId).has_value());
    CHECK_FALSE(store.findImage("fixture-evicted-image").has_value());
    CHECK_FALSE(store.findIdBySeq(first.chatType, first.peerUin, first.sequence).has_value());
    CHECK_FALSE(store.findIdBySeq(third.chatType, third.peerUin, third.sequence).has_value());
    CHECK(store.record(first) > newId);
}

TEST_CASE("BotClient zero history capacity retains one message", "[bot_client][cache]") {
    runtime::BotClient client(nullptr, 0);
    auto& store = client.messageStore();
    const auto first = store.record(sampleMessage(protocol::ChatType::Group, 30001, 1));
    REQUIRE(store.findById(first).has_value());
    const auto second = store.record(sampleMessage(protocol::ChatType::Group, 30001, 2));
    CHECK_FALSE(store.findById(first).has_value());
    CHECK(store.findById(second).has_value());
}

TEST_CASE("BotClient image lookup keeps newest live conversation context across recalls", "[bot_client][cache]") {
    runtime::BotClient client(nullptr);
    auto& store = client.messageStore();
    auto group = sampleMessage(protocol::ChatType::Group, 30001, 42);
    auto photo = protocol::MessageSegment::makeImageRef("fixture-shared-image", "https://fixture.invalid/group");
    photo.ntv2IndexNode = {0x01, 0x02};
    group.segments.push_back(photo);
    const auto groupId = store.record(group);

    auto direct = sampleMessage(protocol::ChatType::Private, 20002, 42);
    photo.url = "https://fixture.invalid/private";
    photo.ntv2IndexNode = {0x03, 0x04};
    direct.segments.push_back(photo);
    const auto privateId = store.record(direct);

    auto nonImage = sampleMessage(protocol::ChatType::Group, 30002, 43);
    auto file = photo;
    file.kind = protocol::SegmentKind::File;
    nonImage.segments.push_back(file);
    store.record(nonImage);
    auto image = store.findImage(photo.fileId);
    REQUIRE(image.has_value());
    CHECK(image->chatType == direct.chatType);
    CHECK(image->peerUin == direct.peerUin);
    CHECK(image->segment.url == photo.url);
    CHECK(image->segment.ntv2IndexNode == photo.ntv2IndexNode);

    store.markRecalled(direct.chatType, direct.peerUin, direct.sequence);
    REQUIRE(store.findById(privateId).has_value());
    CHECK(store.findById(privateId)->recalled);
    CHECK(store.findIdBySeq(direct.chatType, direct.peerUin, direct.sequence) == privateId);
    CHECK(store.record(direct) == privateId);  // A duplicate push does not resurrect a recalled image.
    image = store.findImage(photo.fileId);
    REQUIRE(image.has_value());
    CHECK(image->chatType == group.chatType);
    CHECK(image->peerUin == group.peerUin);
    CHECK(image->segment.url == group.segments.back().url);
    CHECK(image->segment.ntv2IndexNode == group.segments.back().ntv2IndexNode);
    REQUIRE(store.findById(groupId).has_value());
    CHECK_FALSE(store.findById(groupId)->recalled);

    store.markRecalledById(groupId);
    CHECK_FALSE(store.findImage(photo.fileId).has_value());
    REQUIRE(store.findById(groupId).has_value());
    CHECK(store.findById(groupId)->recalled);
    CHECK(store.findIdBySeq(group.chatType, group.peerUin, group.sequence) == groupId);
}

TEST_CASE("BotClient failed offline recall leaves cached message and image intact", "[bot_client][cache]") {
    runtime::BotClient client(nullptr);
    auto message = sampleMessage(protocol::ChatType::Group, 30001, 42);
    SECTION("group") {}
    SECTION("private with resolved UID") {
        message.chatType = protocol::ChatType::Private;
        message.peerUin = 20002;
        client.contacts().learnIdentity(message.peerUin, message.peerUid);
    }
    message.segments.push_back(protocol::MessageSegment::makeImageRef("fixture-recall-image"));
    auto& store = client.messageStore();
    const auto id = store.record(message);
    const auto recall = [&](int64_t messageId) {
        return immediateResult<void>([&](auto callback) {
            client.recallMessageById(messageId, std::move(callback));
        });
    };
    const auto missing = recall(id + 1);
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == "Unknown message_id: " + std::to_string(id + 1));
    checkOffline(recall(id));
    REQUIRE(store.findById(id).has_value());
    CHECK_FALSE(store.findById(id)->recalled);
    CHECK(store.findImage("fixture-recall-image").has_value());
}
