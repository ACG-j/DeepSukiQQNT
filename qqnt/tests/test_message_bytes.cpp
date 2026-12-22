#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <expected>
#include <string_view>
#include <vector>

import deepsuki.qqnt.protocol.message_codec;
import deepsuki.qqnt.protocol.rich_media;

using namespace deepsuki::qqnt::protocol;

namespace {
// Synthetic wire samples captured before the split. Never use the encoder as its own oracle.
std::vector<uint8_t> bytes(std::string_view hex) {
    return parseHex(hex).value();
}
}  // namespace

TEST_CASE("Message elements preserve exact wire bytes and reply mention order", "[message_split]") {
    using M = MessageSegment;
    using Elems = std::vector<std::vector<uint8_t>>;
    CHECK(encodeSegmentElems(M::makeText("hi"), true) == Elems{bytes("0a040a026869")});
    CHECK(encodeSegmentElems(M::makeMention(7, "u7", "@A"), true) ==
          Elems{bytes("0a100a024041620a1802200728004a027537")});
    CHECK(encodeSegmentElems(M::makeFace(14, false, false), true) == Elems{bytes("1202080e")});
    const Elems reply{
        bytes("ea021d08031000180820002a090a070a0571756f746542081002180932027537"),
        bytes("0a100a024037620a1802200728004a027537"),
    };
    CHECK(encodeSegmentElems(M::makeReply(3, 7, "u7", 8, 9, "quote"), true) == reply);
}

TEST_CASE("Common message reads nested preview, packed sequence and mention", "[message_split]") {
    const auto msg = parseCommonMessage(bytes(
        "1a3d0a3b1221ea021e0a01031000180820002a090a070a0571756f746542081002180932027537"
        "12120a100a024037620a1802200728004a02753712021200"));
    REQUIRE(msg.has_value());
    REQUIRE(msg->segments.size() == 3);
    const auto& reply = msg->segments[0];
    CHECK(reply.kind == SegmentKind::Reply);
    CHECK(reply.replySeq == 3);
    CHECK(reply.replyPreview == "quote");
    CHECK(reply.replySenderUid == "u7");
    CHECK(reply.replyMsgUid == 9);
    CHECK(msg->segments[1].kind == SegmentKind::Mention);
    CHECK(msg->segments[1].targetUin == 7);
    CHECK(msg->segments[2].kind == SegmentKind::Face);
}

TEST_CASE("Message send routing and sequence fallback stay stable", "[message_split]") {
    const std::vector segments{MessageSegment::makeText("hi")};
    CHECK(buildSendMsgRequest({ChatType::Group, 42, 0, {}}, segments, 5, 6) ==
          bytes("0a041202082a120808011000180020001a0a0a0812060a040a02686920052806"));
    CHECK(buildSendMsgRequest({ChatType::Private, 0, 7, "u7"}, segments, 5, 6) ==
          bytes("0a080a06080712027537120808011000180020001a0a0a0812060a040a02686920052806"));
    const auto resp = parseSendMsgResponse(bytes("5805"));
    REQUIRE(resp.has_value());
    CHECK(resp->clientSequence == 5);
    CHECK(parseSendMsgResponse({}) == std::unexpected("Empty PbSendMsgResp payload"));
}

TEST_CASE("Push ACK survives a missing message and keeps binary tokens", "[message_split]") {
    const auto packet = parseMsgPushPacket(bytes("1801220300ff01"));
    CHECK(packet.event == std::unexpected("MsgPush missing CommonMessage field 1"));
    CHECK(packet.pushFlag == 1);
    CHECK(buildSsoPushAckRequest(packet.pushToken) == bytes("0a0300ff01"));
    CHECK(parseCommonMessage({}) == std::unexpected("Empty CommonMessage payload"));
}

TEST_CASE("History distinguishes outer errors, inner errors and empty records", "[message_split]") {
    CHECK(buildGetGroupMsgRequest(42, 1, 5) == bytes("0a06082a100118051001"));
    CHECK(buildGetC2CMsgRequest("u7", 1, 5, 7) == bytes("08071202753718012005"));
    CHECK(buildGetRoamMsgRequest("u7", 8) == bytes("0a0275371008180020142802"));
    CHECK(parseGetGroupMsgResponse(bytes("0801120161")) == std::unexpected("SsoGetGroupMsg error 1: a"));
    CHECK(parseGetGroupMsgResponse(bytes("1a050802120162")) == std::unexpected("SsoGetGroupMsg body error 2: b"));
    const auto records = parseGetGroupMsgResponse(bytes("1a023200"));
    REQUIRE(records.has_value());
    CHECK(records->size() == 1);
}

TEST_CASE("Recall and essence requests keep their distinct envelopes", "[message_split]") {
    CHECK(buildGroupRecallMsgRequest(42, 5, 6) == bytes("0801102a1a0608051006180022020800"));
    CHECK(buildC2CRecallMsgRequest("u7", 5, 6, 8, 9) ==
          bytes("08011a027537221408051006188680808080808080012008280030092a04080010003000"));
    CHECK(buildSetEssenceOidb(42, 5, 6, true) == bytes("08ac1d10012206082a10051806"));
}

TEST_CASE("Private single record appends compat RichText.ptt outside elems", "[message_split]") {
    MessageSegment rec;
    rec.kind = SegmentKind::Record;
    rec.preparedElems = {bytes("aa03020830")};
    rec.preparedRichText = bytes("22031a0170");

    // Private single record: RichText contains field 2 (elem) followed by raw compat field 4 (ptt).
    const auto priv = buildSendMsgRequest({ChatType::Private, 0, 7, "u7"}, std::span(&rec, 1), 5, 6);
    CHECK(priv == bytes("0a080a06080712027537120808011000180020001a0e0a0c1205aa0302083022031a017020052806"));

    // Group record does not append compatQMsg to RichText.
    const auto grp = buildSendMsgRequest({ChatType::Group, 42, 0, {}}, std::span(&rec, 1), 5, 6);
    CHECK(grp == bytes("0a041202082a120808011000180020001a090a071205aa0302083020052806"));

    // Multiple records omit single-record compatQMsg.
    const std::vector<MessageSegment> two{rec, rec};
    const auto multi = buildSendMsgRequest({ChatType::Private, 0, 7, "u7"}, two, 5, 6);
    CHECK(multi == bytes("0a080a06080712027537120808011000180020001a100a0e1205aa030208301205aa0302083020052806"));
}
