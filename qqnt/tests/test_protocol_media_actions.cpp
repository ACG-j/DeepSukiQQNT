#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <vector>

import nlohmann.json;
import mcpplibs.mwrap.trantor;

import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.forward_images;
import deepsuki.qqnt.runtime.media_pipeline;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.session.bot_session_types;

using namespace deepsuki::qqnt;

namespace {

std::vector<std::uint8_t> wrapElemsInCommonMessage(
    const std::vector<std::vector<std::uint8_t>>& elems) {
    codec::ProtoWriter msg;
    msg.nestedField(
        1,
        [](codec::ProtoWriter& head) {
            head.varintField(1, 10001U);
            head.stringField(2, "u_sender");
            head.varintField(3, 20002U);
        },
        true);
    msg.nestedField(
        2,
        [](codec::ProtoWriter& content) {
            content.varintField(1, 166U);
            content.varintField(5, 88U);
            content.varintField(6, 1700000000U);
        },
        true);
    msg.nestedField(
        3,
        [&](codec::ProtoWriter& body) {
            body.nestedField(
                1,
                [&](codec::ProtoWriter& rich) {
                    for (const auto& e : elems) {
                        rich.messageField(2, e);
                    }
                },
                true);
        },
        true);
    return msg.take();
}

} // namespace

TEST_CASE("Dice (358) and Rps (359) encode CommonElem 37 QFaceExtra and round-trip", "[media-actions]") {
    const auto diceElems = protocol::encodeSegmentElems(protocol::MessageSegment::makeDice(5), true);
    const auto rpsElems = protocol::encodeSegmentElems(protocol::MessageSegment::makeRps(2), false);
    const auto randDiceElems = protocol::encodeSegmentElems(protocol::MessageSegment::makeDice(0), true);
    REQUIRE(diceElems.size() == 1);
    REQUIRE(rpsElems.size() == 1);
    REQUIRE(randDiceElems.size() == 1);

    std::vector<std::vector<std::uint8_t>> combined{diceElems[0], rpsElems[0], randDiceElems[0]};
    const auto decoded = protocol::parseCommonMessage(wrapElemsInCommonMessage(combined), 20002U);
    REQUIRE(decoded.has_value());
    REQUIRE(decoded->segments.size() == 3);
    CHECK(decoded->segments[0].kind == protocol::SegmentKind::Dice);
    CHECK(decoded->segments[0].faceId == 358U);
    CHECK(decoded->segments[0].subType == 5U);
    CHECK(decoded->segments[1].kind == protocol::SegmentKind::Rps);
    CHECK(decoded->segments[1].faceId == 359U);
    CHECK(decoded->segments[1].subType == 2U);
    CHECK(decoded->segments[2].kind == protocol::SegmentKind::Dice);
    CHECK(decoded->segments[2].subType == 0U);

    // CQ & JSON round-trip
    const auto parsedCq = onebot11::parseCqString("[CQ:dice,result=6][CQ:rps]", false);
    REQUIRE(parsedCq.size() == 2);
    CHECK(parsedCq[0].kind == protocol::SegmentKind::Dice);
    CHECK(parsedCq[0].subType == 6U);
    CHECK(parsedCq[1].kind == protocol::SegmentKind::Rps);
    CHECK(parsedCq[1].subType == 0U);
    CHECK(onebot11::segmentsToCqString(parsedCq) == "[CQ:dice,result=6][CQ:rps]");

    const auto jsonArr = onebot11::segmentsToJsonArray(parsedCq);
    REQUIRE(jsonArr.size() == 2);
    CHECK(jsonArr[0]["type"] == "dice");
    CHECK(jsonArr[0]["data"]["result"] == "6");
    CHECK(jsonArr[1]["type"] == "rps");
    CHECK(jsonArr[1]["data"].empty());

    // Outbound pipeline accepts Dice & Rps without rejecting
    bool preparedOk = false;
    runtime::prepareOutboundSegments(
        {}, protocol::ChatType::Group, 0, {}, parsedCq, {},
        [&](auto res) { preparedOk = res.has_value() && res->segments.size() == 2; });
    CHECK(preparedOk);
}

TEST_CASE("SsoReadedReport group and C2C request builders match acidify wire schema", "[media-actions]") {
    const auto groupBytes = protocol::buildGroupReadReportRequest(90001U, 42U);
    codec::ProtoReader gr(groupBytes);
    std::uint32_t f = 0;
    std::uint32_t wt = 0;
    REQUIRE(gr.nextField(f, wt));
    CHECK(f == 1U);
    CHECK(wt == 2U);
    std::span<const std::uint8_t> innerGroup;
    REQUIRE(gr.readBytes(innerGroup));
    CHECK(gr.done());

    codec::ProtoReader igr(innerGroup);
    std::uint64_t groupUin = 0;
    std::uint64_t groupSeq = 0;
    while (!igr.done()) {
        REQUIRE(igr.nextField(f, wt));
        if (f == 1U) REQUIRE(igr.readU64(groupUin));
        else if (f == 2U) REQUIRE(igr.readU64(groupSeq));
        else REQUIRE(igr.skipField(wt));
    }
    CHECK(groupUin == 90001U);
    CHECK(groupSeq == 42U);

    const auto c2cBytes = protocol::buildC2CReadReportRequest("u_peer", 77U, 1700000123ULL);
    codec::ProtoReader cr(c2cBytes);
    REQUIRE(cr.nextField(f, wt));
    CHECK(f == 2U);
    CHECK(wt == 2U);
    std::span<const std::uint8_t> innerC2c;
    REQUIRE(cr.readBytes(innerC2c));
    CHECK(cr.done());

    codec::ProtoReader icr(innerC2c);
    std::string targetUid;
    std::uint64_t ts = 0;
    std::uint64_t c2cSeq = 0;
    while (!icr.done()) {
        REQUIRE(icr.nextField(f, wt));
        if (f == 2U) REQUIRE(icr.readString(targetUid));
        else if (f == 3U) REQUIRE(icr.readU64(ts));
        else if (f == 4U) REQUIRE(icr.readU64(c2cSeq));
        else REQUIRE(icr.skipField(wt));
    }
    CHECK(targetUid == "u_peer");
    CHECK(ts == 1700000123ULL);
    CHECK(c2cSeq == 77U);
}

TEST_CASE("MessageIdStore indexes Video segments and OneBot routes get_video and mark_msg_as_read", "[media-actions]") {
    trantor::EventLoopThread loopThread;
    loopThread.run();
    auto session = std::make_shared<session::BotSession>(loopThread.getLoop(), session::BotSessionConfig{});
    auto client = std::make_shared<runtime::BotClient>(session);

    protocol::MessageSegment vid;
    vid.kind = protocol::SegmentKind::Video;
    vid.fileId = "vid-uuid-1";
    vid.fileName = "clip.mp4";
    vid.fileSize = 4096;
    vid.width = 1920;
    vid.height = 1080;
    vid.duration = 12;

    protocol::BotMessage msg;
    msg.chatType = protocol::ChatType::Group;
    msg.peerUin = 55501;
    msg.senderUin = 66601;
    msg.sequence = 19;
    msg.timestamp = 1700000500;
    msg.segments = {vid};
    (void)client->messageStore().record(msg);

    const auto found = client->messageStore().findVideo("vid-uuid-1");
    REQUIRE(found.has_value());
    CHECK(found->peerUin == 55501U);
    CHECK(found->segment.width == 1920U);
    CHECK(found->segment.height == 1080U);
    CHECK(found->segment.duration == 12U);
    CHECK(client->messageStore().latestPerPeer().size() == 1U);

    onebot11::OneBot11Config cfg;
    cfg.enableHttp = false;
    cfg.enableWs = false;
    cfg.enableHeartbeats = false;
    onebot11::OneBot11Server server(loopThread.getLoop(), client, cfg);

    auto invoke = [&](const std::string& action, const nlohmann::json& params) {
        std::promise<nlohmann::json> p;
        auto fut = p.get_future();
        server.invokeAction(action, params, [&](nlohmann::json resp) { p.set_value(std::move(resp)); });
        return fut.get();
    };

    CHECK(invoke("get_video", nlohmann::json::object())["retcode"] == 10002);
    CHECK(invoke("get_video", {{"file", "missing-video"}})["retcode"] == 10004);
    CHECK(invoke("mark_msg_as_read", nlohmann::json::object())["retcode"] == 10002);

    // Offline session fails with 10003 (not 1404 unsupported action!)
    CHECK(invoke("get_video", {{"file", "vid-uuid-1"}})["retcode"] == 10003);
    CHECK(invoke("mark_group_msg_as_read", {{"group_id", 55501}, {"message_seq", 19}})["retcode"] == 10003);
}

TEST_CASE("prepareForwardImages uploads inline Image, Record, and Video segments", "[media-actions]") {
    protocol::ForwardNode inlineNode;
    inlineNode.uin = 10001;
    inlineNode.name = "Alice";
    protocol::MessageSegment img = protocol::MessageSegment::makeImageRef("a.png");
    protocol::MessageSegment rec;
    rec.kind = protocol::SegmentKind::Record;
    rec.fileId = "b.silk";
    protocol::MessageSegment vid;
    vid.kind = protocol::SegmentKind::Video;
    vid.fileId = "c.mp4";
    inlineNode.content = {img, rec, vid};

    std::vector<protocol::SegmentKind> uploadedKinds;
    bool ok = false;
    runtime::detail::prepareForwardImages(
        {inlineNode},
        {0},
        [&](protocol::MessageSegment& part, auto done) {
            uploadedKinds.push_back(part.kind);
            part.preparedElems = {{0x08, 0x01}};
            done({});
        },
        [&](auto res) {
            ok = res.has_value() && res->size() == 1 && res->front().content.size() == 3;
        });
    CHECK(ok);
    REQUIRE(uploadedKinds.size() == 3);
    CHECK(uploadedKinds[0] == protocol::SegmentKind::Image);
    CHECK(uploadedKinds[1] == protocol::SegmentKind::Record);
    CHECK(uploadedKinds[2] == protocol::SegmentKind::Video);
}
