#include <atomic>
#include <cstdint>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoopThread.h>
#include <trantor/net/TcpClient.h>
#include <trantor/net/TcpConnection.h>
#include <trantor/net/TcpServer.h>

#include "onebot_transport_fixture.hpp"
#include "onebot_mock_msf.hpp"

import std;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;
using onebot_test::Ob11MockMsf;
using onebot_test::buildMaskedClientTextFrame;
using onebot_test::parseServerWsTextFrames;
using onebot_test::sendRawHttpRequest;

TEST_CASE("OneBot11Server serves authenticated HTTP API, Forward WebSocket actions, and event pushes") {
    trantor::EventLoopThread loopThread;
    loopThread.run();
    auto* loop = loopThread.getLoop();

    Ob11MockMsf mock(loop);
    mock.d2Key = {2, 4, 6, 8, 10, 12, 14, 16, 1, 3, 5, 7, 9, 11, 13, 15};

    session::BotSessionConfig sessCfg;
    sessCfg.transport.msf.host = "127.0.0.1";
    sessCfg.ssoHeartbeatInterval = 300s;

    onebot11::OneBot11Config obCfg;
    obCfg.host = "127.0.0.1";
    obCfg.httpPort = 0;
    obCfg.wsPort = 0;
    obCfg.sharePort = true;
    obCfg.accessToken = "secret-token-xyz";
    obCfg.enableHeartbeats = false;

    std::shared_ptr<session::BotSession> sess;
    std::shared_ptr<runtime::BotClient> client;
    std::unique_ptr<onebot11::OneBot11Server> server;
    std::unique_ptr<onebot11::OneBot11Server> secondServer;
    std::unique_ptr<trantor::TcpServer> webhook;
    std::promise<std::string> webhookPromise;
    auto webhookFuture = webhookPromise.get_future();
    std::atomic<bool> webhookSeen{false};
    std::string webhookBuffer;

    std::promise<void> onlinePromise;
    auto onlineFuture = onlinePromise.get_future();

    std::promise<void> initPromise;
    auto initFuture = initPromise.get_future();
    loop->runInLoop([&]() {
        mock.start();
        webhook = std::make_unique<trantor::TcpServer>(loop, trantor::InetAddress("127.0.0.1", 0), "webhook", true, false);
        webhook->setRecvMessageCallback([&](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buffer) {
            webhookBuffer.append(buffer->peek(), buffer->readableBytes());
            buffer->retrieveAll();
            if (webhookBuffer.find("\r\n\r\n") != std::string::npos) {
                if (!webhookSeen.exchange(true)) webhookPromise.set_value(webhookBuffer);
                conn->send("HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            }
        });
        webhook->start();
        obCfg.httpPostUrls = {"http://localhost:" + std::to_string(webhook->address().toPort()) + "/event"};
        obCfg.webhookSecret = "webhook-secret";
        sessCfg.transport.msf.port = mock.msfPort();
        sessCfg.transport.signUrl =
            "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";

        sess = std::make_shared<session::BotSession>(loop, sessCfg);
        client = std::make_shared<runtime::BotClient>(sess);
        server = std::make_unique<onebot11::OneBot11Server>(loop, client, obCfg);
        server->start();
        auto secondConfig = obCfg;
        secondConfig.httpPostUrls.clear();
        secondConfig.accessToken = "second-token";
        secondConfig.postFormat = "string";
        secondServer = std::make_unique<onebot11::OneBot11Server>(loop, client, secondConfig);
        secondServer->start();

        // Preserve server's onOnline hook while waking test when online
        initPromise.set_value();
    });
    REQUIRE(initFuture.wait_for(3s) == std::future_status::ready);
    const uint16_t port = server->httpPort();
    REQUIRE(port != 0);
    REQUIRE(server->wsPort() == port);
    REQUIRE(secondServer->httpPort() != 0);
    REQUIRE(secondServer->httpPort() != port);

    // Connect BotSession -> triggers SsoInfoSync -> Online
    std::array<uint8_t, 16> a2 = {0xAA};
    std::array<uint8_t, 16> d2 = {0xDD};
    sess->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);

    // Poll until isOnline() (avoiding overwriting server callbacks)
    for (int i = 0; i < 50 && !sess->isOnline(); ++i) {
        std::this_thread::sleep_for(50ms);
    }
    REQUIRE(sess->isOnline());
    client->contacts().learnIdentity(20002, "u_sender");
    REQUIRE(webhookFuture.wait_for(5s) == std::future_status::ready);
    const auto webhookRequest = webhookFuture.get();
    CHECK(webhookRequest.find("POST /event HTTP/1.1") != std::string::npos);
    CHECK(webhookRequest.find("Authorization: Bearer secret-token-xyz") != std::string::npos);
    CHECK(webhookRequest.find("X-Signature: sha1=") != std::string::npos);
    (void)onlinePromise;
    (void)onlineFuture;

    // 1. Auth checks: 401 missing token, 403 wrong token
    const std::string unauthResp = sendRawHttpRequest(
        loop, port, "GET /get_status HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
    CHECK(unauthResp.find("401 Unauthorized") != std::string::npos);

    const std::string badTokenResp = sendRawHttpRequest(
        loop,
        port,
        "GET /get_status?access_token=wrong HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n");
    CHECK(badTokenResp.find("403 Forbidden") != std::string::npos);
    const auto secondResponse = sendRawHttpRequest(loop, secondServer->httpPort(),
        "GET /get_status HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer second-token\r\nConnection: close\r\n\r\n");
    CHECK(secondResponse.find("200 OK") != std::string::npos);

    // 2. HTTP POST /send_group_msg
    const std::string sendBody =
        R"({"group_id":666001,"message":[{"type":"text","data":{"text":"hi ob11"}}]})";
    const std::string sendHttpResp = sendRawHttpRequest(
        loop,
        port,
        "POST /send_group_msg HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Authorization: Bearer secret-token-xyz\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: " + std::to_string(sendBody.size()) + "\r\n"
        "Connection: close\r\n\r\n" +
            sendBody);
    CHECK(sendHttpResp.find("200 OK") != std::string::npos);
    const size_t bodySep = sendHttpResp.find("\r\n\r\n");
    REQUIRE(bodySep != std::string::npos);
    const auto sendJson = nlohmann::json::parse(sendHttpResp.substr(bodySep + 4));
    CHECK(sendJson.at("status") == "ok");
    CHECK(sendJson.at("retcode") == 0);
    const int64_t sentMsgId = sendJson.at("data").at("message_id").get<int64_t>();
    REQUIRE(sentMsgId >= 1);

    const std::string typingBody = R"({"user_id":"20002","event_type":1})";
    const auto typingResp = sendRawHttpRequest(
        loop, port, "POST /set_input_status HTTP/1.1\r\nHost: 127.0.0.1\r\n"
        "Authorization: Bearer secret-token-xyz\r\nContent-Type: application/json\r\n"
        "Content-Length: " + std::to_string(typingBody.size()) + "\r\nConnection: close\r\n\r\n" + typingBody);
    const auto typingSep = typingResp.find("\r\n\r\n");
    REQUIRE(typingSep != std::string::npos);
    CHECK(nlohmann::json::parse(typingResp.substr(typingSep + 4)).at("status") == "ok");

    // AstrBot's node sender IDs are strings, even when group_id is numeric.
    const std::string forwardBody =
        R"({"group_id":666001,"messages":[{"type":"node","data":{"uin":"10001","name":"bot","content":[{"type":"text","data":{"text":"first"}}]}},{"type":"node","data":{"user_id":10001,"nickname":"bot","content":"second"}}]})";
    const std::string forwardResp = sendRawHttpRequest(
        loop, port,
        "POST /send_group_forward_msg HTTP/1.1\r\nHost: 127.0.0.1\r\n"
        "Authorization: Bearer secret-token-xyz\r\nContent-Type: application/json\r\n"
        "Content-Length: " + std::to_string(forwardBody.size()) +
        "\r\nConnection: close\r\n\r\n" + forwardBody);
    const size_t forwardSep = forwardResp.find("\r\n\r\n");
    REQUIRE(forwardSep != std::string::npos);
    const auto forwardJson = nlohmann::json::parse(forwardResp.substr(forwardSep + 4));
    CHECK(forwardJson.at("status") == "ok");
    CHECK(forwardJson.at("data").at("message_id").get<int64_t>() >= 1);

    // A malformed inline image must fail the whole forward, not silently send its text.
    const std::string invalidForwardBody =
        R"({"group_id":666001,"messages":[{"type":"node","data":{"uin":"10001","name":"bot","content":[{"type":"text","data":{"text":"first"}},{"type":"image","data":{"file":"base64://T==="}}]}}]})";
    const std::string invalidForwardResp = sendRawHttpRequest(
        loop, port,
        "POST /send_group_forward_msg HTTP/1.1\r\nHost: 127.0.0.1\r\n"
        "Authorization: Bearer secret-token-xyz\r\nContent-Type: application/json\r\n"
        "Content-Length: " + std::to_string(invalidForwardBody.size()) +
        "\r\nConnection: close\r\n\r\n" + invalidForwardBody);
    const auto invalidForwardSep = invalidForwardResp.find("\r\n\r\n");
    REQUIRE(invalidForwardSep != std::string::npos);
    const auto invalidForwardJson = nlohmann::json::parse(invalidForwardResp.substr(invalidForwardSep + 4));
    CHECK(invalidForwardJson.at("status") == "failed");
    CHECK(invalidForwardJson.at("wording").get<std::string>().starts_with("forward image preparation failed:"));

    // Look up a specific image in a multi-segment message without contacting QQ.
    const auto getImage = [&](const std::string& query) {
        const auto response = sendRawHttpRequest(loop, port,
            "GET /get_image?" + query + " HTTP/1.1\r\nHost: 127.0.0.1\r\n"
            "Authorization: Bearer secret-token-xyz\r\nConnection: close\r\n\r\n");
        const auto sep = response.find("\r\n\r\n");
        REQUIRE(sep != std::string::npos);
        return nlohmann::json::parse(response.substr(sep + 4));
    };
    protocol::BotMessage album;
    album.chatType = protocol::ChatType::Group;
    protocol::MessageSegment photo;
    photo.kind = protocol::SegmentKind::Image;
    photo.fileId = "photo-2";
    photo.fileName = "sample.jpg";
    photo.fileSize = 1234;
    photo.url = "https://example.org/image?id=2&rkey=test";
    album.segments = {protocol::MessageSegment::makeText("album"), photo};
    const auto albumId = client->messageStore().record(album);
    const auto result = getImage("file=photo-2");
    REQUIRE(result.at("retcode") == 0);
    const auto& data = result.at("data");
    CHECK(data.at("url") == photo.url);
    CHECK(data.at("file_name") == photo.fileName);
    CHECK(data.at("file_size") == photo.fileSize);
    CHECK(getImage("file_id=photo-2").at("data") == data);
    CHECK(getImage("file=").at("retcode") == 10002);
    CHECK(getImage("file=missing").at("retcode") == 10004);
    client->messageStore().markRecalledById(albumId);
    CHECK(getImage("file=photo-2").at("retcode") == 10004);

    // Flash image round-trip in CQ/JSON codecs and /get_image
    protocol::MessageSegment flashPhoto;
    flashPhoto.kind = protocol::SegmentKind::Image;
    flashPhoto.fileId = "flash-photo-1";
    flashPhoto.fileName = "flash.jpg";
    flashPhoto.url = "https://gchat.qpic.cn/gchatpic_new/0/0-0-ABCD/0?term=2";
    flashPhoto.summary = "[闪照]";
    flashPhoto.isFlash = true;
    const auto flashJson = onebot11::segmentsToJsonArray({flashPhoto});
    REQUIRE(flashJson.size() == 1);
    CHECK(flashJson[0].at("data").at("is_flash") == true);
    CHECK(flashJson[0].at("data").at("sub_type") == "flash");
    const auto flashCq = onebot11::segmentsToCqString({flashPhoto});
    CHECK(flashCq.find("sub_type=flash") != std::string::npos);
    const auto flashParsed = onebot11::parseCqString(flashCq, false);
    REQUIRE(flashParsed.size() == 1);
    CHECK(flashParsed[0].kind == protocol::SegmentKind::Image);
    CHECK(flashParsed[0].isFlash);

    protocol::BotMessage flashMsg;
    flashMsg.chatType = protocol::ChatType::Group;
    flashMsg.segments = {flashPhoto};
    const auto flashMsgId = client->messageStore().record(flashMsg);
    const auto flashRes = getImage("file=flash-photo-1");
    REQUIRE(flashRes.at("retcode") == 0);
    CHECK(flashRes.at("data").at("is_flash") == true);
    CHECK(flashRes.at("data").at("sub_type") == "flash");
    CHECK(flashRes.at("data").at("url") == flashPhoto.url);
    client->messageStore().markRecalledById(flashMsgId);

    // 3. HTTP GET /get_group_list
    const std::string grpHttpResp = sendRawHttpRequest(
        loop,
        port,
        "GET /get_group_list?access_token=secret-token-xyz HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\nConnection: close\r\n\r\n");
    const size_t grpSep = grpHttpResp.find("\r\n\r\n");
    REQUIRE(grpSep != std::string::npos);
    const auto grpJson = nlohmann::json::parse(grpHttpResp.substr(grpSep + 4));
    REQUIRE(grpJson.at("retcode") == 0);
    REQUIRE(grpJson.at("data").size() == 1);
    CHECK(grpJson.at("data")[0].at("group_id") == 666001);
    CHECK(grpJson.at("data")[0].at("group_name") == "OB11TestGroup");

    // 4. Forward WebSocket client: receive lifecycle + pushed message + invoke get_msg via echo
    auto wsClient = std::make_shared<trantor::TcpClient>(
        loop, trantor::InetAddress("127.0.0.1", port), "TestOB11WSClient");
    std::mutex wsMtx;
    std::string wsBuf;
    bool wsUpgraded = false;
    std::promise<nlohmann::json> pushedMsgPromise;
    auto pushedMsgFuture = pushedMsgPromise.get_future();
    std::promise<nlohmann::json> echoReplyPromise;
    auto echoReplyFuture = echoReplyPromise.get_future();
    std::atomic<bool> gotPush{false};
    std::atomic<bool> gotEcho{false};

    loop->runInLoop([&]() {
        wsClient->setConnectionCallback([&](const trantor::TcpConnectionPtr& conn) {
            if (conn->connected()) {
                conn->send(
                    "GET / HTTP/1.1\r\n"
                    "Host: 127.0.0.1\r\n"
                    "Upgrade: websocket\r\n"
                    "Connection: Upgrade\r\n"
                    "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                    "Sec-WebSocket-Version: 13\r\n"
                    "Authorization: Bearer secret-token-xyz\r\n\r\n");
            }
        });
        wsClient->setMessageCallback([&](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
            std::lock_guard lock(wsMtx);
            wsBuf.append(buf->peek(), buf->readableBytes());
            buf->retrieveAll();
            if (!wsUpgraded) {
                const size_t hdrEnd = wsBuf.find("\r\n\r\n");
                if (hdrEnd == std::string::npos) return;
                wsBuf.erase(0, hdrEnd + 4);
                wsUpgraded = true;
                // Send WS API action get_msg with echo
                const nlohmann::json req = {
                    {"action", "get_msg"},
                    {"params", {{"message_id", sentMsgId}}},
                    {"echo", "e1"},
                };
                auto f = buildMaskedClientTextFrame(req.dump());
                conn->send(reinterpret_cast<const char*>(f.data()), f.size());
            }
            for (const auto& raw : parseServerWsTextFrames(wsBuf)) {
                auto j = nlohmann::json::parse(raw, nullptr, false);
                if (!j.is_object()) continue;
                if (j.contains("echo") && j["echo"] == "e1" && !gotEcho.exchange(true)) {
                    echoReplyPromise.set_value(j);
                } else if (j.contains("post_type") && j["post_type"] == "message" &&
                           !gotPush.exchange(true)) {
                    pushedMsgPromise.set_value(j);
                }
            }
        });
        wsClient->connect();
    });

    REQUIRE(echoReplyFuture.wait_for(5s) == std::future_status::ready);
    const auto echoReply = echoReplyFuture.get();
    CHECK(echoReply.at("retcode") == 0);
    CHECK(echoReply.at("data").at("message_id") == sentMsgId);
    CHECK(echoReply.at("data").at("raw_message") == "hi ob11");

    // Trigger inbound group push from Mock MSF -> check Forward WS receives OB11 message event
    loop->runInLoop([&]() {
        mock.pushGroupMessage(666001, 20002, 888, "incoming hello", true);
    });
    REQUIRE(pushedMsgFuture.wait_for(5s) == std::future_status::ready);
    const auto pushed = pushedMsgFuture.get();
    CHECK(pushed.at("post_type") == "message");
    CHECK(pushed.at("message_type") == "group");
    CHECK(pushed.at("group_id") == 666001);
    CHECK(pushed.at("user_id") == 20002);
    CHECK(pushed.at("raw_message").get<std::string>().starts_with("incoming hello"));
    const auto& segments = pushed.at("message");
    REQUIRE(segments.size() == 4);
    const auto imageUrl = "https://example.invalid/image?id=1&rkey=fixture";
    const auto stickerUrl = "https://example.invalid/sticker?id=2&rkey=fixture";
    CHECK(segments[1].at("data").value("url", "") == imageUrl);
    CHECK(segments[2].at("data").value("url", "") == stickerUrl);
    CHECK(segments[3].at("data").value("url", "") == "https://example.invalid/legacy.jpg");
    // Each configured OneBot endpoint resolves the two NTV2 images; neither resolves the legacy URL.
    const auto sticker = getImage("file=fixture-sticker");
    CHECK(sticker.at("retcode") == 0);
    CHECK(sticker.at("data").is_object());
    if (sticker.at("data").is_object()) {
        CHECK(sticker.at("data").at("url") == stickerUrl);
    }
    CHECK(getImage("file=legacy.jpg").at("data").at("url") == "https://example.invalid/legacy.jpg");
    CHECK(mock.imageDownloadCount.load() == 5);

    // #18: omitting message_seq or passing 0 resolves latestMessageSeq first.
    {
        auto callHistory = [&](nlohmann::json params) {
            auto promise = std::make_shared<std::promise<nlohmann::json>>();
            auto future = promise->get_future();
            loop->runInLoop([&, promise, params = std::move(params)] {
                server->invokeAction("get_group_msg_history", params,
                                     [promise](nlohmann::json resp) { promise->set_value(std::move(resp)); });
            });
            REQUIRE(future.wait_for(3s) == std::future_status::ready);
            return future.get();
        };
        mock.groupExtraCount = 0;
        mock.lastGroupHistoryStart = 0;
        mock.lastGroupHistoryEnd = 0;
        mock.latestGroupSeq = 558010;
        const auto omitted = callHistory({{"group_id", 666001}, {"count", 15}});
        CHECK(omitted.at("retcode") == 0);
        CHECK(mock.groupExtraCount.load() == 1);
        CHECK(mock.lastGroupHistoryStart.load() == 557996);
        CHECK(mock.lastGroupHistoryEnd.load() == 558010);

        mock.groupExtraCount = 0;
        const auto zeroSeq = callHistory({{"group_id", 666001}, {"message_seq", 0}, {"count", 10}});
        CHECK(zeroSeq.at("retcode") == 0);
        CHECK(mock.groupExtraCount.load() == 1);
        CHECK(mock.lastGroupHistoryStart.load() == 558001);
        CHECK(mock.lastGroupHistoryEnd.load() == 558010);

        mock.groupExtraCount = 0;
        mock.latestGroupSeq = 0;
        const auto emptyGroup = callHistory({{"group_id", 666001}, {"count", 10}});
        CHECK(emptyGroup.at("retcode") == 0);
        CHECK(emptyGroup.at("data").at("messages").empty());
        CHECK(mock.groupExtraCount.load() == 1);
    }

    // get_record validates file and rejects unimplemented transcoding cleanly.
    {
        auto callRecord = [&](nlohmann::json params) {
            auto promise = std::make_shared<std::promise<nlohmann::json>>();
            auto future = promise->get_future();
            loop->runInLoop([&, promise, params = std::move(params)] {
                server->invokeAction("get_record", params,
                                     [promise](nlohmann::json resp) { promise->set_value(std::move(resp)); });
            });
            REQUIRE(future.wait_for(3s) == std::future_status::ready);
            return future.get();
        };
        CHECK(callRecord({}).at("retcode") == 10002);
        CHECK(callRecord({{"file", "missing.amr"}, {"out_format", "mp3"}}).at("retcode") == 10003);
        CHECK(callRecord({{"file", "missing.amr"}, {"out_format", "wav"}}).at("retcode") == 10004);
        CHECK(callRecord({{"file", "missing.amr"}}).at("retcode") == 10004);
    }

    // Start and restart on the same event-loop turn, before the response can arrive.
    std::unique_ptr<onebot11::OneBot11Server> history;
    auto historyResult = std::make_shared<std::promise<nlohmann::json>>();
    auto reply = historyResult->get_future();
    loop->runInLoop([&, historyResult] {
        onebot11::OneBot11Config cfg;
        cfg.enableHttp = cfg.enableWs = cfg.enableHeartbeats = false;
        history = std::make_unique<onebot11::OneBot11Server>(loop, client, cfg);
        history->start();
        history->invokeAction("get_group_msg_history", {{"group_id", 666001}, {"message_seq", 20}},
                              [historyResult](nlohmann::json response) { historyResult->set_value(std::move(response)); });
        history->stop();
        history->start();
    });
    const auto status = reply.wait_for(3s);
    CHECK(status == std::future_status::ready);
    if (status == std::future_status::ready) {
        const auto response = reply.get();
        CHECK(response.at("retcode") == 10003);
        CHECK(response.dump().find("History request cancelled") != std::string::npos);
    }

    // Clean teardown on loop
    std::promise<void> stopPromise;
    auto stopFuture = stopPromise.get_future();
    loop->runInLoop([&]() {
        history.reset();
        wsClient->disconnect();
        wsClient.reset();
        server->stop();
        server.reset();
        secondServer->stop();
        secondServer.reset();
        webhook->stop();
        webhook.reset();
        client.reset();
        sess.reset();
        stopPromise.set_value();
    });
    REQUIRE(stopFuture.wait_for(3s) == std::future_status::ready);
    CHECK(mock.frameError() == "");
}
