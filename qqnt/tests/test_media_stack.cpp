#include <cstdint>
#include <cstring>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.long_msg;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.runtime.forward_images;
import deepsuki.qqnt.runtime.outbound_image;
import deepsuki.qqnt.util.saturating_u32;

import nlohmann.json;

using namespace deepsuki::qqnt;

TEST_CASE("U32 fields saturate instead of wrapping above the protocol limit") {
    using deepsuki::qqnt::detail::saturatingU32;
    constexpr std::uint64_t max32 = std::numeric_limits<std::uint32_t>::max();
    static_assert(saturatingU32(max32 + 1) == max32);
    CHECK(saturatingU32(0) == 0);
    CHECK(saturatingU32(max32 - 1) == max32 - 1);
    CHECK(saturatingU32(max32) == max32);
    CHECK(saturatingU32(max32 + 1) == max32);
    CHECK(saturatingU32(std::numeric_limits<std::uint64_t>::max()) == max32);
}

TEST_CASE("image probe reads PNG IHDR") {
    std::vector<std::uint8_t> png(24, 0);
    png[0] = 0x89;
    png[1] = 'P';
    png[2] = 'N';
    png[3] = 'G';
    png[16] = 0;
    png[17] = 0;
    png[18] = 0;
    png[19] = 2;
    png[20] = 0;
    png[21] = 0;
    png[22] = 0;
    png[23] = 3;
    auto probed = protocol::probeImage(png);
    REQUIRE(probed.has_value());
    CHECK(probed->format == 1001);
    CHECK(probed->width == 2);
    CHECK(probed->height == 3);
}

TEST_CASE("record probe rejects truncated wav and accepts silk") {
    std::vector<std::uint8_t> wav{'R', 'I', 'F', 'F'};
    CHECK_FALSE(protocol::probeAudio(wav).has_value());
    const char* silk = "#!SILK_V3\n";
    std::vector<std::uint8_t> bytes(silk, silk + std::strlen(silk));
    auto ok = protocol::probeAudio(bytes);
    REQUIRE(ok.has_value());
    CHECK(ok->silk);
}

TEST_CASE("NTV2 upload request uses the group image command") {
    protocol::RichMediaFile file;
    file.bytes = {0xff, 0xd8, 0xff, 0xd9};
    file.fileName = "a.jpg";
    file.md5Hex = "AA";
    file.sha1Hex = "BB";
    file.typeCode = 1;
    file.picFormat = 1000;
    auto oidb = protocol::buildRichUploadOidb(protocol::RichMediaKind::Image, true, 42, "", file, nullptr, 0, "", 7);
    CHECK(protocol::oidbTrpcCommand(0x11c4, 100) == "OidbSvcTrpcTcp.0x11c4_100");
    CHECK_FALSE(oidb.empty());
}

TEST_CASE("group file list request and long message resid round-trip") {
    auto listed = protocol::buildGroupFileListOidb(9, "/", 0, 10);
    CHECK_FALSE(listed.empty());
    protocol::ForwardNode node;
    node.uin = 3;
    node.name = "n";
    node.content.push_back(protocol::MessageSegment::makeText("hi"));
    std::vector<protocol::ForwardNode> nodes{node};
    auto send = protocol::buildLongMsgSendRequest(true, "uid", 9, nodes, 6);
    CHECK_FALSE(send.empty());
    auto gzip = protocol::gzipCompress(std::vector<std::uint8_t>{1, 2, 3, 4, 5});
    auto plain = protocol::gzipDecompress(gzip);
    REQUIRE(plain.has_value());
    CHECK(plain->size() == 5);
    CHECK((*plain)[4] == 5);
}

namespace {

std::span<const std::uint8_t> messageField(std::span<const std::uint8_t> data, std::uint32_t wanted) {
    codec::ProtoReader reader(data);
    std::uint32_t field = 0, wire = 0;
    while (reader.nextField(field, wire)) {
        if (field == wanted && wire == 2) {
            std::span<const std::uint8_t> value;
            REQUIRE(reader.readBytes(value));
            return value;
        }
        REQUIRE(reader.skipField(wire));
    }
    FAIL("missing protobuf message field " << wanted);
    return {};
}

} // namespace

TEST_CASE("group uploads use the decoded file URI basename when name is omitted") {
    const auto parsed = onebot11::parseMessageJson(nlohmann::json::parse(
        R"([{"type":"file","data":{"file":"file:///tmp/%E4%B8%AD%20+%2520.zip"}}])"), false);
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->size() == 1);
    const auto& seg = parsed->front();
    REQUIRE(seg.fileName.empty());
    const auto name = runtime::detail::fileNameOf(seg.fileId);
    const auto upload = protocol::buildGroupFileUploadOidb(42, "/", name, 12, {}, {}, {});
    const auto packet = protocol::decodeOidb(upload);
    REQUIRE(packet.has_value());
    const auto field = messageField(messageField(packet->body, 1), 6);
    CHECK(std::string(field.begin(), field.end()) == "中 +%20.zip");
}

TEST_CASE("outbound names only decode file URIs and preserve literal punctuation") {
    using runtime::detail::fileNameOf;
    CHECK(fileNameOf("file:///C:/tmp/%e3%83%aa%3F%23.zip") == "リ?#.zip");
    CHECK(fileNameOf("file:///tmp/nested%2Ffile%20name.txt") == "file name.txt");
    CHECK(fileNameOf("file:///tmp/%GG%2.txt%") == "%GG%2.txt%");
    CHECK(fileNameOf("/tmp/a%20b.txt") == "a%20b.txt");
    CHECK(fileNameOf("https://example.invalid/a%20b.txt?v=1") == "a%20b.txt");
}

TEST_CASE("NTV2 private image download uses the self UID and the original index node") {
    codec::ProtoWriter index;
    index.stringField(2, "fixture-private-image");
    index.varintField(3, 0);
    index.varintField(99, 42);  // An extension the local decoder need not understand.
    const auto packet = protocol::buildRichDownloadOidb(
        protocol::RichMediaKind::Image, false, 12345, "u_self", index.data());
    const auto oidb = protocol::decodeOidb(packet);
    REQUIRE(oidb.has_value());
    CHECK(oidb->command == 0x11c5);
    CHECK(oidb->service == 200);
    CHECK(oidb->reserved == 1);
    const auto scene = messageField(messageField(oidb->body, 1), 2);
    codec::ProtoWriter expected;
    expected.varintField(101, 2);
    expected.varintField(102, 1);
    expected.varintField(200, 1);
    expected.nestedField(201, [](codec::ProtoWriter& user) {
        user.varintField(1, 2);
        user.stringField(2, "u_self");
    });
    CHECK(std::vector<uint8_t>(scene.begin(), scene.end()) == expected.data());
    const auto node = messageField(messageField(oidb->body, 3), 1);
    CHECK(std::vector<uint8_t>(node.begin(), node.end()) == index.data());
}

TEST_CASE("inline image names come from their decoded format", "[image-filename]") {
    // The OneBot 11 PNG example is also the public reproducer in issue #10.
    const std::string pngRef =
        "base64://iVBORw0KGgoAAAANSUhEUgAAABQAAAAVCAIAAADJt1n/AAAAKElEQVQ4EWPk5+RmIBcwkasRpG9UM4mhNxpgowFGMARGEwnBIEJVAAAdBgBNAZf+QAAAAABJRU5ErkJggg==";
    const auto png = net::decodeResourceBase64(std::string_view(pngRef).substr(9));
    REQUIRE(png.has_value());
    const auto image = runtime::detail::describeOutboundImage(*png, pngRef);
    REQUIRE(image.has_value());
    CHECK(image->fileName == "image.png");
    CHECK(image->picFormat == 1001);
    CHECK(image->width == 20);
    CHECK(image->height == 21);

    for (const auto ref : {"file:///fixtures/original.png", "https://example.invalid/original.png?x=1"}) {
        const auto named = runtime::detail::describeOutboundImage(*png, ref);
        REQUIRE(named.has_value());
        CHECK(named->fileName == "original.png");
        CHECK(named->picFormat == image->picFormat);
        CHECK(named->bytes == image->bytes);
        CHECK(named->md5Hex == image->md5Hex);
        CHECK(named->sha1Hex == image->sha1Hex);
    }

    for (const bool isGroup : {false, true}) {
        const auto upload = protocol::buildRichUploadOidb(
            protocol::RichMediaKind::Image, isGroup, 42, "fixture", *image, nullptr, 0, "", 7);
        const auto body = protocol::decodeOidb(upload);
        REQUIRE(body.has_value());
        const auto fileInfo = messageField(messageField(messageField(body->body, 2), 1), 1);
        const auto fileName = messageField(fileInfo, 4);
        CHECK(std::string(fileName.begin(), fileName.end()) == "image.png");
    }

    // Minimal JPEG frame header for the format probe.
    constexpr std::string_view jpegRef = "base64:///9j/wAALCAABAAEBAREA/9k=";
    const auto jpeg = net::decodeResourceBase64(jpegRef.substr(9));
    REQUIRE(jpeg.has_value());
    const auto inlineJpeg = runtime::detail::describeOutboundImage(*jpeg, jpegRef);
    REQUIRE(inlineJpeg.has_value());
    CHECK(inlineJpeg->fileName == "image.jpg");
    CHECK(inlineJpeg->picFormat == 1000);
    CHECK_FALSE(runtime::detail::describeOutboundImage({0}, pngRef).has_value());
}

TEST_CASE("forward inline images are prepared before encoding group and private messages", "[forward-images]") {
    const bool isGroup = GENERATE(true, false);
    auto segments = onebot11::parseMessageJson(nlohmann::json::parse(
        R"([{"type":"text","data":{"text":"with image"}},{"type":"image","data":{"file":"file:///fixture.png"}}])"),
        false);
    REQUIRE(segments.has_value());
    REQUIRE(segments->size() == 2);
    protocol::ForwardNode inlineNode;
    inlineNode.content = std::move(*segments);
    CHECK(inlineNode.content[1].preparedElems.empty());

    codec::ProtoWriter fixture;
    fixture.nestedField(8, [](auto& image) { image.stringField(2, "fixture-image"); }, true);
    const auto imageElem = fixture.take();
    auto raw = inlineNode.content[1];
    raw.rawElem = imageElem;
    auto ready = inlineNode.content[1];
    ready.preparedElems = {imageElem};
    protocol::ForwardNode cachedNode;
    cachedNode.content = {raw, ready, inlineNode.content[1]};
    // A reference must not trigger a new fetch, even if one cached segment
    // lacks upload metadata. Already encoded elements remain intact.
    inlineNode.content.push_back(ready);

    std::function<void(runtime::detail::ForwardImageResult)> complete;
    bool encoded = false;
    runtime::detail::prepareForwardImages(
        {std::move(inlineNode), std::move(cachedNode)}, {0},
        [&](auto& image, auto done) {
            REQUIRE_FALSE(static_cast<bool>(complete));
            CHECK(image.fileId == "file:///fixture.png");
            complete = [&image, &imageElem, done = std::move(done)](auto result) {
                image.preparedElems = {imageElem};
                done(std::move(result));
            };
        },
        [&](auto prepared) {
            REQUIRE(prepared.has_value());
            CHECK(prepared->at(1).content[0].rawElem == imageElem);
            CHECK(prepared->at(1).content[1].preparedElems.front() == imageElem);
            CHECK(prepared->at(1).content[2].preparedElems.empty());
            const auto request = protocol::buildLongMsgSendRequest(isGroup, "fixture-peer", isGroup ? 42 : 0, *prepared, 6);
            const auto plain = protocol::gzipDecompress(messageField(messageField(request, 2), 4));
            REQUIRE(plain.has_value());
            const auto msg = messageField(messageField(messageField(*plain, 2), 2), 1);
            const auto rich = messageField(messageField(msg, 3), 1);
            codec::ProtoReader reader(rich);
            std::uint32_t field = 0, wire = 0;
            std::span<const std::uint8_t> elem;
            REQUIRE(reader.nextField(field, wire));
            REQUIRE(field == 2);
            REQUIRE(reader.readBytes(elem));
            auto text = messageField(messageField(elem, 1), 1);
            CHECK(std::string(text.begin(), text.end()) == "with image");
            for (int i = 0; i < 2; ++i) {
                REQUIRE(reader.nextField(field, wire));
                REQUIRE(field == 2);
                REQUIRE(reader.readBytes(elem));
                CHECK(std::vector<std::uint8_t>(elem.begin(), elem.end()) == imageElem);
            }
            CHECK(reader.done());
            encoded = true;
        });
    CHECK_FALSE(encoded);
    REQUIRE(static_cast<bool>(complete));
    complete({});
    CHECK(encoded);
}

TEST_CASE("forward image preparation stops instead of sending a text-only message", "[forward-images]") {
    const bool uploadFails = GENERATE(true, false);
    protocol::MessageSegment image;
    image.kind = protocol::SegmentKind::Image;
    protocol::ForwardNode node;
    node.content = {protocol::MessageSegment::makeText("with image"), image, image};
    int uploads = 0;
    int completions = 0;
    runtime::detail::prepareForwardImages(
        {std::move(node)}, {0},
        [&](auto&, auto done) {
            ++uploads;
            if (uploadFails) done(std::unexpected(std::string("fixture unavailable")));
            else done({});
        },
        [&](auto result) {
            ++completions;
            REQUIRE_FALSE(result.has_value());
            CHECK(result.error() == (uploadFails ? "forward image preparation failed: fixture unavailable"
                                                 : "forward image upload returned no message elements"));
        });
    CHECK(uploads == 1);
    CHECK(completions == 1);
}

TEST_CASE("forward card preserves metadata and preview text") {
    const std::vector<std::string> previews{"Alice: A < B & C", "Bob: next"};
    const auto elem = protocol::buildForwardRichMsgElem("test-resid", previews);
    REQUIRE_FALSE(elem.empty());
    codec::ProtoReader outer(elem);
    std::uint32_t field = 0, wire = 0;
    REQUIRE(outer.nextField(field, wire));
    REQUIRE(field == 51);
    std::span<const std::uint8_t> light;
    REQUIRE(outer.readBytes(light));
    codec::ProtoReader inner(light);
    REQUIRE(inner.nextField(field, wire));
    REQUIRE(field == 1);
    std::span<const std::uint8_t> packed;
    REQUIRE(inner.readBytes(packed));
    REQUIRE(packed.size() > 1);
    REQUIRE(packed.front() == 1);
    const auto inflated = codec::zlibInflate(packed.subspan(1));
    REQUIRE(inflated.has_value());
    const auto card = nlohmann::json::parse(inflated->begin(), inflated->end());
    CHECK(card.at("app") == "com.tencent.multimsg");
    CHECK(card.at("meta").at("detail").at("resid") == "test-resid");
    CHECK(card.at("meta").at("detail").at("news").at(0).at("text") == previews[0]);
    CHECK(nlohmann::json::parse(card.at("extra").get<std::string>()).at("tsum") == 2);
}

TEST_CASE("music segment becomes a light app card") {
    auto segs = onebot11::parseCqString("[CQ:music,type=qq,title=Song,url=https://example.test/a]", false);
    REQUIRE(segs.size() == 1);
    CHECK(segs[0].kind == protocol::SegmentKind::LightApp);
    CHECK(segs[0].appPayload.find("Song") != std::string::npos);
    auto dice = onebot11::parseCqString("[CQ:dice]", false);
    REQUIRE(dice.size() == 1);
    CHECK(dice[0].kind == protocol::SegmentKind::Dice);
}
