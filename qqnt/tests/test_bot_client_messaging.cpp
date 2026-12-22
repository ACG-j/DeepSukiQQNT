#include <atomic>
#include <cstdint>
#include <catch2/catch_test_macros.hpp>
#include <trantor/net/EventLoopThread.h>

#include "mock_msf_runtime_server.hpp"
#include "messaging_push_fixture.hpp"

import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;
using codec::ProtoWriter;
using messaging_test::buildTestGroupPushPayload;
using messaging_test::MockMsfRuntimeServer;

namespace {

std::vector<uint8_t> buildPlainGroupPush(
    uint64_t groupUin,
    uint64_t senderUin,
    std::string_view senderUid,
    uint64_t seq,
    std::string_view text) {
    ProtoWriter msg;
    msg.nestedField(1, [&](ProtoWriter& rh) {
        rh.varintField(1, senderUin);
        rh.stringField(2, senderUid);
        rh.varintField(5, 10001);
        rh.nestedField(8, [&](ProtoWriter& grp) {
            grp.varintField(1, groupUin);
            grp.stringField(4, "GroupNick");
        });
    });
    msg.nestedField(2, [&](ProtoWriter& ch) {
        ch.varintField(1, 82);
        ch.varintField(4, 123456);
        ch.varintField(5, seq);
        ch.varintField(6, 1700000200);
    });
    msg.nestedField(3, [&](ProtoWriter& body) {
        body.nestedField(1, [&](ProtoWriter& rt) {
            rt.nestedField(2, [&](ProtoWriter& elem) {
                elem.nestedField(1, [&](ProtoWriter& t) {
                    t.stringFieldAlways(1, text);
                });
            });
        });
    });
    ProtoWriter push;
    push.messageField(1, msg.data());
    return push.data();
}

}  // namespace

TEST_CASE("BotClient resolves UID lazily, sends messages, and tracks push/recall IDs end-to-end") {
    trantor::EventLoopThread loopThread;
    loopThread.run();

    MockMsfRuntimeServer mock(loopThread.getLoop());
    SECTION("one friend page and a cached member") {}
    SECTION("friend and member resolved on the second page") { mock.paginate = true; }
    mock.d2Key = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    std::promise<void> srvPromise;
    auto srvFuture = srvPromise.get_future();
    loopThread.getLoop()->runInLoop([&]() {
        mock.start();
        srvPromise.set_value();
    });
    REQUIRE(srvFuture.wait_for(3s) == std::future_status::ready);

    session::BotSessionConfig cfg;
    cfg.transport.msf.host = "127.0.0.1";
    cfg.transport.msf.port = mock.msfPort();
    cfg.transport.signUrl =
        "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
    cfg.ssoHeartbeatInterval = 300s;

    auto sess = std::make_shared<session::BotSession>(loopThread.getLoop(), cfg);
    auto client = std::make_unique<runtime::BotClient>(sess);

    // Offline gate check
    std::promise<std::expected<runtime::SentMessageInfo, std::string>> offlinePromise;
    auto offlineFuture = offlinePromise.get_future();
    client->sendGroupMessage(
        100,
        {protocol::MessageSegment::makeText("nope")},
        [&](auto res) { offlinePromise.set_value(std::move(res)); });
    REQUIRE(offlineFuture.wait_for(2s) == std::future_status::ready);
    REQUIRE(!offlineFuture.get().has_value());

    std::promise<void> onlinePromise;
    auto onlineFuture = onlinePromise.get_future();
    std::promise<std::pair<int64_t, protocol::BotMessage>> msgPromise;
    auto msgFuture = msgPromise.get_future();

    runtime::BotClientCallbacks cbs;
    cbs.onOnline = [&]() { onlinePromise.set_value(); };
    cbs.onMessage = [&](const protocol::BotMessage& msg, int64_t msgId) {
        msgPromise.set_value({msgId, msg});
    };
    client->setCallbacks(std::move(cbs));

    std::array<uint8_t, 16> a2 = {0xAA};
    std::array<uint8_t, 16> d2 = {0xDD};
    sess->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    REQUIRE(onlineFuture.wait_for(5s) == std::future_status::ready);
    REQUIRE(sess->isOnline());

    // Send private message to UIN 888001 (UID not cached yet -> auto-triggers 0xfd4_1)
    std::promise<std::expected<runtime::SentMessageInfo, std::string>> sendPromise;
    auto sendFuture = sendPromise.get_future();
    auto callbackToken = std::make_shared<int>(7);
    std::weak_ptr<int> callbackLifetime = callbackToken;
    client->sendPrivateMessage(
        888001,
        {protocol::MessageSegment::makeText("hello alice")},
        [&, callbackToken](auto res) { sendPromise.set_value(std::move(res)); });
    callbackToken.reset();
    REQUIRE(sendFuture.wait_for(5s) == std::future_status::ready);
    const auto sendRes = sendFuture.get();
    REQUIRE(sendRes.has_value());
    std::promise<void> callbackComplete;
    auto callbackCompleteFuture = callbackComplete.get_future();
    loopThread.getLoop()->queueInLoop([&callbackComplete]() { callbackComplete.set_value(); });
    REQUIRE(callbackCompleteFuture.wait_for(2s) == std::future_status::ready);
    CHECK(callbackLifetime.expired());
    CHECK(mock.friendPullCount.load() == (mock.paginate ? 2 : 1));
    if (mock.paginate) {
        CHECK(client->contacts().resolveUid(888000) == "u_first_friend");
        REQUIRE(client->contacts().friendCategories().size() == 1);
        CHECK(client->contacts().friendCategories().front().name == "First page");
    }
    CHECK(mock.sendMsgCount.load() == 1);
    CHECK(sendRes->messageId >= 1);
    CHECK(sendRes->protocolResult.sequence == 4201);
    CHECK(client->contacts().resolveUid(888001) == "u_friend_888");

    const auto direct = client->messageStore().findById(sendRes->messageId);
    REQUIRE(direct.has_value());
    CHECK(direct->chatType == protocol::ChatType::Private);
    CHECK(direct->peerUin == 888001);
    CHECK(direct->peerUid == "u_friend_888");
    CHECK(direct->senderUid == "u_self");
    protocol::OutboundMessageTarget peer;
    peer.chatType = protocol::ChatType::Private;
    peer.peerUin = 888001;
    peer.peerUid = "u_friend_888";
    CHECK(mock.copyLastSendBody() == protocol::buildSendMsgRequest(peer, direct->segments, 1001, direct->random));

    protocol::BotGroupMember member;
    member.groupUin = 555001;
    member.uin = 888001;
    member.uid = "u_friend_888";
    member.nickname = "Alice";
    member.card = "Group Alice";
    if (!mock.paginate) client->contacts().setGroupMembers(555001, {member});
    std::promise<std::expected<runtime::SentMessageInfo, std::string>> mentionPromise;
    auto mentionFuture = mentionPromise.get_future();
    client->sendGroupMessage(555001, {protocol::MessageSegment::makeMention(888001)},
        [&](auto res) { mentionPromise.set_value(std::move(res)); });
    REQUIRE(mentionFuture.wait_for(5s) == std::future_status::ready);
    const auto mentionResult = mentionFuture.get();
    REQUIRE(mentionResult.has_value());
    const auto mentionRecord = client->messageStore().findById(mentionResult->messageId);
    REQUIRE(mentionRecord.has_value());
    REQUIRE(mentionRecord->segments.size() == 1);
    CHECK(mentionRecord->segments[0].targetUid == "u_friend_888");
    CHECK(mentionRecord->segments[0].text == "@Group Alice");

    CHECK(mock.memberPullCount.load() == (mock.paginate ? 2 : 0));
    if (mock.paginate) {
        CHECK(client->contacts().resolveUid(888002) == "u_first_member");
        CHECK(client->contacts().groupMembers(555001).size() == 2);
    }

    // The fake server reuses its sequence. Conversation IDs must remain distinct,
    // while both outbound paths draw from the same client sequence.
    CHECK(mentionResult->messageId != sendRes->messageId);
    protocol::OutboundMessageTarget group;
    group.groupUin = 555001;
    CHECK(mock.copyLastSendBody() ==
          protocol::buildSendMsgRequest(group, mentionRecord->segments, 1002, mentionRecord->random));

    // Push inbound group message -> check MessageIdStore and enrichment
    const auto pushBytes = buildTestGroupPushPayload(555001, 888001, "u_friend_888", 9001, "pong");
    loopThread.getLoop()->runInLoop([&]() {
        mock.pushServerSso("trpc.msg.olpush.OlPushService.MsgPush", pushBytes);
    });
    REQUIRE(msgFuture.wait_for(5s) == std::future_status::ready);
    const auto [pushedId, pushedMsg] = msgFuture.get();
    CHECK(pushedMsg.senderUin == 888001);
    CHECK(pushedMsg.peerUin == 555001);
    auto stored = client->messageStore().findById(pushedId);
    REQUIRE(stored.has_value());
    CHECK(stored->sequence == 9001);

    // Clean teardown before loopThread exits
    std::promise<void> destroyPromise;
    auto destroyFuture = destroyPromise.get_future();
    loopThread.getLoop()->runInLoop([&]() {
        client.reset();
        sess.reset();
        destroyPromise.set_value();
    });
    REQUIRE(destroyFuture.wait_for(3s) == std::future_status::ready);
    CHECK(mock.frameError() == "");
}

TEST_CASE("BotClient sends SsoPushAck when MsgPush has field 3 non-zero and field 4 token") {
    trantor::EventLoopThread loopThread;
    loopThread.run();

    MockMsfRuntimeServer mock(loopThread.getLoop());
    mock.d2Key = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    std::promise<void> srvPromise;
    loopThread.getLoop()->runInLoop([&]() {
        mock.start();
        srvPromise.set_value();
    });
    REQUIRE(srvPromise.get_future().wait_for(3s) == std::future_status::ready);

    session::BotSessionConfig cfg;
    cfg.transport.msf.host = "127.0.0.1";
    cfg.transport.msf.port = mock.msfPort();
    cfg.transport.signUrl =
        "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
    cfg.ssoHeartbeatInterval = 300s;

    auto sess = std::make_shared<session::BotSession>(loopThread.getLoop(), cfg);
    auto client = std::make_unique<runtime::BotClient>(sess);

    std::promise<void> onlinePromise;
    auto onlineFuture = onlinePromise.get_future();
    std::atomic<int> msgCount{0};
    std::atomic<int> otherPushCount{0};
    client->setCallbacks({
        .onOnline = [&]() { onlinePromise.set_value(); },
        .onMessage = [&](const protocol::BotMessage&, int64_t) { ++msgCount; },
        .onOtherPushPacket = [&](const codec::SsoResponse&) { ++otherPushCount; },
    });

    std::array<uint8_t, 16> a2 = {0xAA};
    std::array<uint8_t, 16> d2 = {0xDD};
    sess->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    REQUIRE(onlineFuture.wait_for(5s) == std::future_status::ready);

    // Push without field 3/4 does not trigger SsoPushAck.
    auto noAckPush = buildTestGroupPushPayload(555001, 888001, "u_friend_888", 9002, "no-ack");
    loopThread.getLoop()->runInLoop([&]() {
        mock.pushServerSso("trpc.msg.olpush.OlPushService.MsgPush", noAckPush);
    });
    for (int i = 0; i < 40 && msgCount.load() < 1; ++i) {
        std::this_thread::sleep_for(25ms);
    }
    REQUIRE(msgCount.load() == 1);
    CHECK(mock.pushAckCount.load() == 0);

    // Push with field 3 = 1 and field 4 bytes sends SsoPushAck { 1: token }.
    const std::array<uint8_t, 4> tokenBytes{0xDE, 0xAD, 0xBE, 0xEF};
    ProtoWriter ackPush;
    // Append field 1 (CommonMessage), field 3 = 1, field 4 = tokenBytes.
    codec::ProtoReader pr(noAckPush);
    uint32_t f = 0, wt = 0;
    std::span<const uint8_t> commonMsg;
    while (!pr.done() && pr.nextField(f, wt)) {
        if (f == 1 && wt == 2) (void)pr.readBytes(commonMsg);
        else (void)pr.skipField(wt);
    }
    ackPush.messageField(1, commonMsg);
    ackPush.varintField(3, 1);
    ackPush.bytesField(4, tokenBytes);
    loopThread.getLoop()->runInLoop([&]() {
        mock.pushServerSso("trpc.msg.olpush.OlPushService.MsgPush", ackPush.data());
    });
    for (int i = 0; i < 80 && mock.pushAckCount.load() < 1; ++i) {
        std::this_thread::sleep_for(25ms);
    }
    REQUIRE(mock.pushAckCount.load() == 1);
    CHECK(mock.lastPushAckBody == protocol::buildSsoPushAckRequest(tokenBytes));
    CHECK(otherPushCount.load() == 0);

    std::promise<void> destroyPromise;
    auto destroyFuture = destroyPromise.get_future();
    loopThread.getLoop()->runInLoop([&]() {
        client.reset();
        sess.reset();
        destroyPromise.set_value();
    });
    REQUIRE(destroyFuture.wait_for(3s) == std::future_status::ready);
    CHECK(mock.frameError() == "");
}

TEST_CASE("BotClient answers #suki locally and can be turned off") {
    trantor::EventLoopThread loopThread;
    loopThread.run();

    MockMsfRuntimeServer mock(loopThread.getLoop());
    mock.d2Key = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    std::promise<void> srvPromise;
    loopThread.getLoop()->runInLoop([&]() {
        mock.start();
        srvPromise.set_value();
    });
    REQUIRE(srvPromise.get_future().wait_for(3s) == std::future_status::ready);

    session::BotSessionConfig cfg;
    cfg.transport.msf.host = "127.0.0.1";
    cfg.transport.msf.port = mock.msfPort();
    cfg.transport.signUrl = "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
    cfg.ssoHeartbeatInterval = 300s;

    auto sess = std::make_shared<session::BotSession>(loopThread.getLoop(), cfg);
    auto client = std::make_unique<runtime::BotClient>(sess);
    std::atomic<int> msgCount{0};
    client->setCallbacks({
        .onMessage = [&](const protocol::BotMessage&, int64_t) { ++msgCount; },
    });

    std::array<uint8_t, 16> a2 = {0xAA};
    std::array<uint8_t, 16> d2 = {0xDD};
    sess->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    for (int i = 0; i < 50 && !sess->isOnline(); ++i) {
        std::this_thread::sleep_for(50ms);
    }
    REQUIRE(sess->isOnline());

    const auto command = buildPlainGroupPush(555001, 888001, "u_friend_888", 9101, "  #suki  ");
    loopThread.getLoop()->runInLoop([&]() {
        mock.pushServerSso("trpc.msg.olpush.OlPushService.MsgPush", command);
    });
    for (int i = 0; i < 80 && mock.sendMsgCount.load() < 1; ++i) {
        std::this_thread::sleep_for(25ms);
    }
    REQUIRE(mock.sendMsgCount.load() == 1);
    CHECK(msgCount.load() == 0);
    const auto reply = mock.copyLastSendBody();
    const std::string replyText(reply.begin(), reply.end());
    CHECK(replyText.find("DeepSuki QQNT " + std::string(kFrameworkVersion)) != std::string::npos);
    CHECK(replyText.find("在线时长") != std::string::npos);

    loopThread.getLoop()->runInLoop([&]() {
        mock.pushServerSso("trpc.msg.olpush.OlPushService.MsgPush", command);
    });
    std::this_thread::sleep_for(200ms);
    CHECK(mock.sendMsgCount.load() == 1);
    CHECK(msgCount.load() == 0);

    const auto ordinary = buildPlainGroupPush(555001, 888001, "u_friend_888", 9102, "hello #suki");
    loopThread.getLoop()->runInLoop([&]() {
        mock.pushServerSso("trpc.msg.olpush.OlPushService.MsgPush", ordinary);
    });
    for (int i = 0; i < 80 && msgCount.load() < 1; ++i) {
        std::this_thread::sleep_for(25ms);
    }
    CHECK(msgCount.load() == 1);

    client->setSukiCommandEnabled(false);
    const auto disabled = buildPlainGroupPush(555001, 888001, "u_friend_888", 9103, "#suki");
    loopThread.getLoop()->runInLoop([&]() {
        mock.pushServerSso("trpc.msg.olpush.OlPushService.MsgPush", disabled);
    });
    for (int i = 0; i < 80 && msgCount.load() < 2; ++i) {
        std::this_thread::sleep_for(25ms);
    }
    CHECK(msgCount.load() == 2);
    CHECK(mock.sendMsgCount.load() == 1);

    std::promise<void> destroyPromise2;
    loopThread.getLoop()->runInLoop([&]() {
        client.reset();
        sess.reset();
        destroyPromise2.set_value();
    });
    REQUIRE(destroyPromise2.get_future().wait_for(3s) == std::future_status::ready);
    CHECK(mock.frameError() == "");
}

TEST_CASE("MessageIdStore persists high-water mark across restarts") {
    const auto stateFile =
        std::filesystem::temp_directory_path() /
        ("deepsuki_msgid_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".state");
    std::error_code ec;
    std::filesystem::remove(stateFile, ec);

    protocol::BotMessage msg1;
    msg1.chatType = protocol::ChatType::Private;
    msg1.peerUin = 12345;
    msg1.sequence = 1;

    int64_t firstId = 0;
    {
        runtime::MessageIdStore store;
        REQUIRE(store.setStateFile(stateFile.string()).has_value());
        firstId = store.record(msg1);
        CHECK(firstId > 1);
    }

    int64_t secondId = 0;
    {
        runtime::MessageIdStore store2;
        REQUIRE(store2.setStateFile(stateFile.string()).has_value());
        protocol::BotMessage msg2 = msg1;
        msg2.sequence = 2;
        secondId = store2.record(msg2);
        CHECK(secondId >= firstId + 1024);
    }

    std::filesystem::remove(stateFile, ec);
}
