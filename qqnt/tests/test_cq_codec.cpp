#include <catch2/catch_test_macros.hpp>

import std;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.protocol.message_types;

import nlohmann.json;

using namespace deepsuki::qqnt;

TEST_CASE("CQ codec converts array and CQ-string messages bidirectionally with proper escaping") {
    const std::string cq =
        "hello &amp; &#91;test&#93;[CQ:at,qq=12345][CQ:face,id=14][CQ:reply,id=99][CQ:json,data={\"a\":1&#44;\"b\":2}]";
    const auto segs = onebot11::parseCqString(cq);
    REQUIRE(segs.size() == 5);
    CHECK(segs[0].kind == protocol::SegmentKind::Text);
    CHECK(segs[0].text == "hello & [test]");
    CHECK(segs[1].kind == protocol::SegmentKind::Mention);
    CHECK(segs[1].targetUin == 12345);
    CHECK(segs[2].kind == protocol::SegmentKind::Face);
    CHECK(segs[2].faceId == 14);
    CHECK(segs[3].kind == protocol::SegmentKind::Reply);
    CHECK(segs[3].replySeq == 99);
    CHECK(segs[4].kind == protocol::SegmentKind::LightApp);
    CHECK(segs[4].appPayload == "{\"a\":1,\"b\":2}");

    const std::string roundTrip = onebot11::segmentsToCqString(segs);
    const auto segs2 = onebot11::parseCqString(roundTrip);
    REQUIRE(segs2.size() == 5);
    CHECK(segs2[0].text == segs[0].text);
    CHECK(segs2[4].appPayload == segs[4].appPayload);

    const auto arrJson = onebot11::segmentsToJsonArray(segs);
    auto fromJson = onebot11::parseMessageJson(arrJson);
    REQUIRE(fromJson.has_value());
    REQUIRE(fromJson->size() == 5);
    CHECK((*fromJson)[1].targetUin == 12345);
}

TEST_CASE("CQ codec includes file_hash in file array segments") {
    protocol::MessageSegment seg;
    seg.kind = protocol::SegmentKind::File;
    seg.fileId = "offline-uuid-1";
    seg.fileName = "notes.txt";
    seg.fileSize = 512;
    seg.fileHash = "crc-hash-xyz";
    const auto arr = onebot11::segmentsToJsonArray({seg});
    REQUIRE(arr.size() == 1);
    CHECK(arr[0].at("type") == "file");
    const auto& data = arr[0].at("data");
    CHECK(data.at("file") == "offline-uuid-1");
    CHECK(data.at("name") == "notes.txt");
    CHECK(data.at("file_size") == "512");
    CHECK(data.at("file_hash") == "crc-hash-xyz");
    CHECK_FALSE(data.contains("busid"));

    seg.busiType = 102;
    const auto withBus = onebot11::segmentsToJsonArray({seg});
    REQUIRE(withBus.size() == 1);
    CHECK(withBus[0].at("data").at("busid") == 102);
}
