#include "../src/runtime/forward_images.hpp"
#include "../src/runtime/outbound_image.hpp"
#include "../src/util/saturating_u32.hpp"

#include "deepsuki/qqnt/crypto/hash.hpp"
#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "deepsuki/qqnt/codec/sso.hpp"
#include "deepsuki/qqnt/highway/frame.hpp"
#include "deepsuki/qqnt/net/resource_loader.hpp"
#include "deepsuki/qqnt/onebot11/cq_codec.hpp"
#include "deepsuki/qqnt/runtime/media_pipeline.hpp"
#include "deepsuki/qqnt/protocol/group_fs.hpp"
#include "deepsuki/qqnt/protocol/long_msg.hpp"
#include "deepsuki/qqnt/protocol/qzone.hpp"
#include "deepsuki/qqnt/session/keystore_file.hpp"
#include "deepsuki/qqnt/protocol/rich_media.hpp"
#include "deepsuki/qqnt/protocol/social_ops.hpp"
#include "deepsuki/qqnt/protocol/system_services.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoopThread.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <limits>
#include <vector>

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

TEST_CASE("resource base64 rejects malformed input and decodes long data") {
    auto decoded = net::decodeResourceBase64("SGVsbG8gV29ybGQ=");
    REQUIRE(decoded.has_value());
    CHECK(std::string(decoded->begin(), decoded->end()) == "Hello World");
    CHECK(net::decodeResourceBase64("TQ").value() == std::vector<std::uint8_t>{'M'});
    CHECK(net::decodeResourceBase64("TQ==\r\n").value() == std::vector<std::uint8_t>{'M'});
    CHECK_FALSE(net::decodeResourceBase64("T===").has_value());
    CHECK_FALSE(net::decodeResourceBase64("TQ=A").has_value());
    CHECK_FALSE(net::decodeResourceBase64("T").has_value());
    CHECK_FALSE(net::decodeResourceBase64("TR==").has_value());
    CHECK_FALSE(net::decodeResourceBase64(std::string("TQ") + char(0x80)).has_value());
    CHECK(net::decodeResourceBase64(std::string(4096, 'A'))->size() == 3072);
}

TEST_CASE("resource file reads are bounded and delivered through the event loop") {
    const auto path = std::filesystem::temp_directory_path() / "deepsuki-resource-loader-test";
    { std::ofstream out(path, std::ios::binary); out << "resource"; }
    trantor::EventLoopThread thread;
    thread.run();
    std::promise<net::ResourceResult> promise;
    auto future = promise.get_future();
    net::loadResource(thread.getLoop(), path.string(), [&promise](auto result) { promise.set_value(std::move(result)); });
    REQUIRE(future.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    auto result = future.get();
    REQUIRE(result.has_value());
    CHECK(std::string(result->begin(), result->end()) == "resource");
    std::filesystem::resize_file(path, 100U * 1024U * 1024U + 1);
    std::promise<net::ResourceResult> oversized;
    auto oversizedFuture = oversized.get_future();
    net::loadResource(thread.getLoop(), path.string(), [&oversized](auto value) { oversized.set_value(std::move(value)); });
    REQUIRE(oversizedFuture.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    auto failed = oversizedFuture.get();
    REQUIRE_FALSE(failed.has_value());
    CHECK(failed.error() == "resource exceeds 100 MiB");
    std::filesystem::remove(path);
}

TEST_CASE("resource work does not retain callbacks after event loop shutdown") {
    const auto path = std::filesystem::temp_directory_path() / "deepsuki-resource-shutdown-test";
    { std::ofstream out(path, std::ios::binary); out << "resource"; }
    auto token = std::make_shared<int>(42);
    std::weak_ptr<int> weak = token;
    {
        trantor::EventLoopThread thread;
        thread.run();
        net::loadResource(thread.getLoop(), path.string(), [token](auto) {});
        token.reset();
    }
    CHECK(weak.expired());
    std::filesystem::remove(path);
}

TEST_CASE("outbound preparation releases callback state after completion and failure") {
    for (bool invalid : {false, true}) {
        auto token = std::make_shared<int>(42);
        std::weak_ptr<int> weak = token;
        bool called = false;
        std::vector<protocol::MessageSegment> segments;
        if (invalid) { protocol::MessageSegment s; s.kind = protocol::SegmentKind::Dice; segments.push_back(s); }
        runtime::prepareOutboundSegments({}, protocol::ChatType::Group, 0, {}, std::move(segments), {},
            [token, &called](auto) { called = true; });
        token.reset();
        CHECK(called);
        CHECK(weak.expired());
    }
}

TEST_CASE("Highway frame round-trips a chunk") {
    std::vector<std::uint8_t> file{'a', 'b', 'c', 'd'};
    std::vector<std::uint8_t> ticket{1, 2, 3, 4};
    std::vector<std::uint8_t> sig{9, 9};
    auto frames = highway::buildUploadFrames("10001", 1600001604, 1003, ticket, {}, sig, file, 2);
    REQUIRE(frames.size() == 2);
    auto first = highway::decodeHighwayFrame(frames[0]);
    REQUIRE(first.has_value());
    CHECK(first->errorCode == 0);
    CHECK(first->body.size() == 2);
    CHECK(first->body[0] == 'a');
    auto encoded = highway::encodeHighwayFrame(
        highway::HighwayRequestHead{},
        {});
    encoded[0] = 0x28;
    // A response head with error code 0 is an empty protobuf plus delimiters.
    std::vector<std::uint8_t> response{0x28, 0, 0, 0, 0, 0, 0, 0, 0, 0x29};
    auto decoded = highway::decodeHighwayFrame(response);
    REQUIRE(decoded.has_value());
    CHECK(decoded->errorCode == 0);
}

TEST_CASE("Highway validates the entire head before returning data", "[highway]") {
    auto packet = [](const std::vector<std::uint8_t>& head) {
        std::vector<std::uint8_t> result{0x28, 0, 0, 0, static_cast<std::uint8_t>(head.size()), 0, 0, 0, 1};
        result.insert(result.end(), head.begin(), head.end());
        result.push_back('X');
        result.push_back(0x29);
        return result;
    };
    codec::ProtoWriter ok;
    ok.nestedField(2, [](auto& segment) { segment.varintField(5, 7); });
    ok.varintField(3, 0);
    const auto decoded = highway::decodeHighwayFrame(packet(ok.data()));
    REQUIRE(decoded);
    CHECK(decoded->hasSegRet);
    CHECK(decoded->segRet == 7);
    CHECK(decoded->body == std::vector<std::uint8_t>{'X'});

    auto truncatedTag = ok.data();
    truncatedTag.push_back(0x80);
    CHECK_FALSE(highway::decodeHighwayFrame(packet(truncatedTag)));

    codec::ProtoWriter badSegment;
    const std::array<std::uint8_t, 1> incompleteTag{0x80};
    badSegment.bytesField(2, incompleteTag);
    CHECK_FALSE(highway::decodeHighwayFrame(packet(badSegment.data())));

    auto badLength = packet(ok.data());
    badLength[4] += 1;
    CHECK_FALSE(highway::decodeHighwayFrame(badLength));
}

TEST_CASE("Highway upload frame bytes are stable for an empty file and uneven chunks", "[highway]") {
    const std::vector<std::uint8_t> file{'a', 'b', 'c', 'd', 'e'};
    const std::vector<std::uint8_t> ticket{1, 2, 3};
    const std::vector<std::uint8_t> info{4};
    const std::vector<std::uint8_t> sig{5, 6};
    const auto fileBytes = std::span<const std::uint8_t>(file);
    for (const auto content : {fileBytes, fileBytes.first(0)}) {
        const auto frames = highway::buildUploadFrames("fixture", 6, 7, ticket, info, sig, content, 2);
        REQUIRE(frames.size() == (content.empty() ? 1 : 3));
        for (std::size_t i = 0; i < frames.size(); ++i) {
            const auto offset = i * 2;
            const auto data = content.subspan(offset, std::min<std::size_t>(2, content.size() - offset));
            highway::HighwayRequestHead head;
            head.uin = "fixture";
            head.seq = static_cast<std::uint32_t>(i + 1);
            head.appId = head.loginAppId = 6;
            head.commandId = 7;
            head.fileSize = content.size();
            head.dataOffset = offset;
            head.dataLength = static_cast<std::uint32_t>(data.size());
            head.serviceTicket = ticket;
            head.extendInfo = info;
            head.loginSig = sig;
            const auto all = crypto::md5(content);
            head.fileMd5.assign(all.begin(), all.end());
            if (!data.empty()) {
                const auto part = crypto::md5(data);
                head.chunkMd5.assign(part.begin(), part.end());
            }
            CHECK(frames[i] == highway::encodeHighwayFrame(head, data));
        }
    }
    const auto defaultSize = highway::buildUploadFrames("fixture", 6, 7, ticket, info, sig, file, 0);
    const auto explicitSize = highway::buildUploadFrames("fixture", 6, 7, ticket, info, sig, file, 1024 * 1024);
    CHECK(defaultSize == explicitSize);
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

TEST_CASE("record probe rejects wav and accepts silk") {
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

TEST_CASE("qzone gtk and album url stay free of cookie material") {
    CHECK(protocol::qzoneGtk("test") == 2090756197U);
    const auto url = protocol::qzoneAlbumListUrl(10001, 20002, protocol::qzoneGtk("test"), 0, 10);
    CHECK(url.find("hostUin=10001&uin=20002") != std::string::npos);
    CHECK(url.find("fcg_list_album_v3") != std::string::npos);
    CHECK(url.find("g_tk=2090756197") != std::string::npos);
    CHECK(url.find("skey") == std::string::npos);
    const auto photos = protocol::qzonePhotoListUrl(10001, 20002, "a&b", 123, 10, 30);
    CHECK(photos.find("hostUin=10001&uin=20002") != std::string::npos);
    CHECK(photos.find("topicId=a%26b") != std::string::npos);
    const auto feeds = protocol::qzoneFeedListUrl(10001, protocol::qzoneGtk("test"), 20);
    CHECK(feeds.find("/proxy/domain/taotao.qq.com/cgi-bin/") != std::string::npos);
    CHECK(feeds.find("emotion_cgi_msglist_v6") != std::string::npos);
    CHECK(feeds.find("uin=10001&hostUin=10001") != std::string::npos);
    CHECK(feeds.find("pos=20") != std::string::npos);
    CHECK(feeds.find("g_tk=2090756197") != std::string::npos);
    CHECK(feeds.find("skey") == std::string::npos);
}

TEST_CASE("qzone form escapes user supplied values") {
    CHECK(protocol::qzoneForm({{"content", "a&b=中 +"}, {"tid", "1/2"}}) ==
          "content=a%26b%3D%E4%B8%AD%20%2B&tid=1%2F2");
}

TEST_CASE("qzone web hosts use the parent domain credential") {
    CHECK(protocol::qzoneCookieDomain("user.qzone.qq.com") == "qzone.qq.com");
    CHECK(protocol::qzoneCookieDomain("h5.qzone.qq.com") == "qzone.qq.com");
    CHECK(protocol::qzoneCookieDomain("qun.qq.com") == "qun.qq.com");
}

TEST_CASE("qzone image upload response requires complete metadata") {
    auto image = protocol::qzoneParseUploadedImage(
        R"({"data":{"albumid":"a","lloc":"b","sloc":"c","type":1,"height":100,"width":200,"pre":"https://example.test/a?bo=abc%2B123&other=1"}})");
    REQUIRE(image.has_value());
    CHECK(image->richval == ",a,b,c,1,100,200,,100,200");
    CHECK(image->picBo == "abc+123");
    CHECK_FALSE(protocol::qzoneParseUploadedImage(R"({"data":{"ret":-435,"msg":"failed"}})").has_value());
    CHECK_FALSE(protocol::qzoneParseUploadedImage(R"({"data":{"albumid":"a"}})").has_value());
}

TEST_CASE("qzone publish form preserves image and private visibility parameters") {
    const std::vector<protocol::QzoneUploadedImage> images{{",a,b,c,1,100,200,,100,200", "first"},
                                                           {",d,e,f,1,300,400,,300,400", "second"}};
    const auto form = protocol::qzonePublishForm(10001, "hello", "private", images);
    CHECK(form.at("ugc_right") == "64");
    CHECK(form.at("who_can_see") == "2");
    CHECK(form.at("secret") == "1");
    CHECK(form.at("richval") == ",a,b,c,1,100,200,,100,200\t,d,e,f,1,300,400,,300,400");
    CHECK(form.at("pic_bo") == "first,second");
}

TEST_CASE("qzone publishing uploads images before publishing and stops on failure") {
    std::vector<std::string> urls;
    std::vector<std::map<std::string, std::string>> forms;
    bool completed = false;
    protocol::QzonePostTransport mock = [&](auto*, std::string url, auto, std::string,
        std::map<std::string, std::string> fields, auto callback) {
        urls.push_back(std::move(url));
        forms.push_back(std::move(fields));
        if (urls.size() == 1)
            callback(protocol::QzoneHttpResult{200, R"({"data":{"albumid":"a","lloc":"b","sloc":"c","type":1,"height":100,"width":200,"pre":"https://example.test/?bo=first"}})"});
        else callback(protocol::QzoneHttpResult{200, R"({"code":0,"tid":"new"})"});
    };
    protocol::qzonePublish(nullptr, 10001, "fixture", "hello", {"ZmFrZQ=="}, "private",
        [&](auto result) { completed = result.has_value(); }, mock);
    CHECK(completed);
    REQUIRE(urls.size() == 2);
    CHECK(urls[0].find("cgi_upload_image") != std::string::npos);
    CHECK(urls[1].find("emotion_cgi_publish_v6") != std::string::npos);
    CHECK(forms[0].at("picfile") == "ZmFrZQ==");
    CHECK(forms[1].at("ugc_right") == "64");
    CHECK(forms[1].at("pic_bo") == "first");

    urls.clear();
    bool failed = false;
    protocol::QzonePostTransport broken = [&](auto*, std::string url, auto, std::string,
        std::map<std::string, std::string>, auto callback) {
        urls.push_back(std::move(url));
        callback(protocol::QzoneHttpResult{200, R"({"data":{"ret":-435}})"});
    };
    protocol::qzonePublish(nullptr, 10001, "fixture", "hello", {"ZmFrZQ=="}, "public",
        [&](auto result) { failed = !result.has_value(); }, broken);
    CHECK(failed);
    CHECK(urls.size() == 1);
}

TEST_CASE("keystore round-trips tickets without printing them") {
    session::KeystoreSnapshot snap;
    snap.uin = 10001;
    snap.uid = "u_synthetic_10001";
    snap.deviceName = "DeepSuki-QQNT";
    snap.guid.fill(0x11);
    snap.a2 = {1, 2, 3, 4};
    snap.d2 = {5, 6, 7, 8};
    snap.d2Key.fill(0x22);
    const auto path = (std::filesystem::temp_directory_path() / "deepsuki-keystore-test.json").string();
    REQUIRE(session::saveKeystoreFile(path, snap).has_value());
    auto loaded = session::loadKeystoreFile(path);
    REQUIRE(loaded.has_value());
    CHECK(loaded->uin == 10001);
    CHECK(loaded->uid == "u_synthetic_10001");
    CHECK(loaded->a2 == snap.a2);
    CHECK(loaded->d2 == snap.d2);
    CHECK(loaded->d2Key == snap.d2Key);
    CHECK(loaded->canFastLogin());
    std::ifstream in(path);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(text.find("WLoginSigs") != std::string::npos);
    CHECK(text.find("\"Uin\": 10001") != std::string::npos);
    in.close();
    std::error_code removeError;
    std::filesystem::remove(path, removeError);
    CHECK_FALSE(removeError);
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

TEST_CASE("social and rkey oidb commands match the verified service ids") {
    auto admin = protocol::decodeOidb(protocol::buildSetGroupAdminOidb(10001, "u_test", true));
    REQUIRE(admin.has_value());
    CHECK(admin->command == 0x1096);
    CHECK(admin->service == 1);

    auto removed = protocol::decodeOidb(protocol::buildDeleteFriendOidb("u_test", true));
    REQUIRE(removed.has_value());
    CHECK(removed->command == 0x126b);
    CHECK(removed->service == 0);

    auto request = protocol::decodeOidb(protocol::buildSetFriendRequestOidb("u_test", false));
    REQUIRE(request.has_value());
    CHECK(request->command == 0xb5d);
    CHECK(request->service == 44);

    auto like = protocol::decodeOidb(protocol::buildFriendLikeOidb("u_test", 3));
    REQUIRE(like.has_value());
    CHECK(like->command == 0x7e5);
    CHECK(like->service == 104);

    protocol::RecallNudgeRequest nudge;
    CHECK_FALSE(protocol::buildRecallNudgeOidb(nudge).has_value());
    nudge.group = true;
    nudge.peerUin = 7;
    nudge.sequence = 9;
    nudge.messageUid = 42;
    auto recall = protocol::buildRecallNudgeOidb(nudge);
    REQUIRE(recall.has_value());
    auto recallOidb = protocol::decodeOidb(*recall);
    REQUIRE(recallOidb.has_value());
    CHECK(recallOidb->command == 0xf51);
    CHECK(recallOidb->service == 1);

    const auto imageUrl = protocol::ntImageDownloadUrl("EhQAfile", "CAQSK-key", false);
    CHECK(imageUrl.find("appid=1406") != std::string::npos);
    CHECK(imageUrl.find("fileid=EhQAfile") != std::string::npos);
    CHECK(imageUrl.find("rkey=CAQSK-key") != std::string::npos);
    CHECK(protocol::ntImageDownloadUrl("EhQAfile", "", true).empty());
    CHECK(protocol::ntImageDownloadUrl("", "rkey", true).empty());

    auto rkey = protocol::decodeOidb(protocol::buildFetchRKeyOidb());
    REQUIRE(rkey.has_value());
    CHECK(rkey->command == 0x9067);
    CHECK(rkey->service == 202);

    auto ocr = protocol::decodeOidb(protocol::buildImageOcrOidb("https://example.test/ocr"));
    REQUIRE(ocr.has_value());
    CHECK(ocr->command == 0xe07);
    CHECK(ocr->service == 0);
}
