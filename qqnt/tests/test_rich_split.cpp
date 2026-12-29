
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

import deepsuki.qqnt.crypto.hash;
import deepsuki.qqnt.protocol.rich_media;

namespace {

namespace protocol = deepsuki::qqnt::protocol;
using Bytes = std::vector<std::uint8_t>;
using protocol::RichMediaKind;

} // namespace

TEST_CASE("Rich media keeps probe failures separate from image description fallback", "[rich_split]") {
    const Bytes header{
        0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a,
        0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 1, 2, 0, 0, 0, 3,
    };
    const auto png = protocol::describeImage(header, {});
    CHECK(png.fileName == "image.png");
    CHECK(png.picFormat == 1001);
    CHECK(png.width == 258);
    CHECK(png.height == 3);
    CHECK(png.bytes == header);

    const Bytes unknown{'a', 'b', 'c'};
    const auto probe = protocol::probeImage(unknown);
    REQUIRE_FALSE(probe.has_value());
    CHECK(probe.error() == "unsupported image container; expected png, jpeg, gif, bmp, or webp");
    const auto fallback = protocol::describeImage(unknown, "custom");
    CHECK(fallback.fileName == "custom.jpg");
    CHECK(fallback.picFormat == 1000);
    CHECK(fallback.width == 0);
    CHECK(fallback.height == 0);
    CHECK(fallback.md5Hex == "900150983CD24FB0D6963F7D28E17F72");
    CHECK(fallback.sha1Hex == "A9993E364706816ABA3E25717850C26C9CD0D89D");

    const auto unsupported = protocol::describeRecord(unknown, {});
    REQUIRE_FALSE(unsupported.has_value());
    CHECK(unsupported.error() ==
          "record must be SILK, AMR, or RIFF/WAVE; external transcoding is required for other formats");
}

TEST_CASE("Rich media describes prefixed SILK with duration rounded from complete frames", "[rich_split]") {
    Bytes silk{0x02, '#', '!', 'S', 'I', 'L', 'K', '_', 'V', '3', '\n'};
    for (int i = 0; i < 51; ++i) {
        // SILK v3 frame lengths are little-endian uint16.
        silk.insert(silk.end(), {0x01, 0x00, 0x42});
    }
    // End the synthetic stream with a zero length, not an additional frame.
    silk.insert(silk.end(), {0x00, 0x00});
    const auto voice = protocol::describeRecord(silk, {});
    REQUIRE(voice.has_value());
    CHECK(voice->fileName == "voice.silk");
    CHECK(voice->typeCode == 3);
    CHECK(voice->durationSeconds == 2);
    CHECK(voice->bytes == silk);
}

TEST_CASE("Rich media image download keeps group and UID scenes and raw index node", "[rich_split]") {
    // Noncanonical field order is intentional: the node must be forwarded verbatim.
    constexpr std::array<std::uint8_t, 4> index{0x10, 0x07, 0x08, 0x00};
    const Bytes privatePacket{
        0x08, 0xc5, 0x23, 0x10, 0xc8, 0x01, 0x22, 0x2c, 0x0a, 0x1e, 0x0a, 0x05, 0x08, 0x01,
        0x10, 0xc8, 0x01, 0x12, 0x11, 0xa8, 0x06, 0x02, 0xb0, 0x06, 0x01, 0xc0, 0x0c, 0x01,
        0xca, 0x0c, 0x05, 0x08, 0x02, 0x12, 0x01, 0x75, 0x1a, 0x02, 0x08, 0x02, 0x1a, 0x0a,
        0x0a, 0x04, 0x10, 0x07, 0x08, 0x00, 0x12, 0x02, 0x12, 0x00, 0x60, 0x01,
    };
    const Bytes groupPacket{
        0x08, 0xc4, 0x23, 0x10, 0xc8, 0x01, 0x22, 0x2a, 0x0a, 0x1c, 0x0a, 0x05, 0x08, 0x01,
        0x10, 0xc8, 0x01, 0x12, 0x0f, 0xa8, 0x06, 0x02, 0xb0, 0x06, 0x01, 0xc0, 0x0c, 0x02,
        0xd2, 0x0c, 0x03, 0x08, 0xac, 0x02, 0x1a, 0x02, 0x08, 0x02, 0x1a, 0x0a, 0x0a, 0x04,
        0x10, 0x07, 0x08, 0x00, 0x12, 0x02, 0x12, 0x00, 0x60, 0x01,
    };
    CHECK(protocol::buildRichDownloadOidb(RichMediaKind::Image, false, 300, "u", index) == privatePacket);
    CHECK(protocol::buildRichDownloadOidb(RichMediaKind::Image, true, 300, "u", index) == groupPacket);
}

TEST_CASE("Rich media private video upload retains thumbnail and explicit empty fields", "[rich_split]") {
    const protocol::RichMediaFile clip{
        .bytes = {1, 2}, .fileName = "v", .md5Hex = "M", .sha1Hex = "S", .durationSeconds = 3, .typeCode = 2,
    };
    const protocol::RichMediaFile thumbnail{
        .bytes = {3}, .fileName = "t", .md5Hex = {}, .sha1Hex = {}, .width = 2, .height = 1, .picFormat = 1001,
    };
    const Bytes packet{
        0x08, 0xe9, 0x23, 0x10, 0x64, 0x22, 0x74, 0x0a, 0x1d, 0x0a, 0x04, 0x08, 0x01, 0x10,
        0x64, 0x12, 0x11, 0xa8, 0x06, 0x02, 0xb0, 0x06, 0x02, 0xc0, 0x0c, 0x01, 0xca, 0x0c,
        0x05, 0x08, 0x02, 0x12, 0x01, 0x75, 0x1a, 0x02, 0x08, 0x02, 0x12, 0x53, 0x0a, 0x15,
        0x0a, 0x11, 0x08, 0x02, 0x12, 0x01, 0x4d, 0x1a, 0x01, 0x53, 0x22, 0x01, 0x76, 0x2a,
        0x02, 0x08, 0x02, 0x40, 0x03, 0x10, 0x00, 0x0a, 0x16, 0x0a, 0x12, 0x08, 0x01, 0x22,
        0x01, 0x74, 0x2a, 0x05, 0x08, 0x01, 0x10, 0xe9, 0x07, 0x30, 0x02, 0x38, 0x01, 0x48,
        0x01, 0x10, 0x64, 0x10, 0x01, 0x18, 0x00, 0x20, 0x82, 0x01, 0x28, 0x01, 0x32, 0x15,
        0x0a, 0x04, 0x08, 0x00, 0x12, 0x00, 0x12, 0x05, 0x1a, 0x03, 0x80, 0x01, 0x00, 0x1a,
        0x06, 0x2a, 0x00, 0x62, 0x00, 0x6a, 0x00, 0x38, 0x0a, 0x40, 0x00,
    };
    CHECK(protocol::buildRichUploadOidb(RichMediaKind::Video, false, 0, "u", clip, &thumbnail, 0, {}, 130) == packet);
}

TEST_CASE("Rich media upload response keeps primary and thumbnail endpoints separate", "[rich_split]") {
    const Bytes wire{
        0x22, 0x41, 0x12, 0x3f, 0x0a, 0x01, 0x4b, 0x1a, 0x05, 0x08, 0x81, 0x84, 0x8c, 0x20,
        0x1a, 0x07, 0x08, 0x81, 0x84, 0x8c, 0x20, 0x10, 0x00, 0x32, 0x19, 0x0a, 0x0c, 0x0a,
        0x0a, 0x0a, 0x04, 0x1a, 0x02, 0x41, 0x42, 0x12, 0x02, 0x69, 0x64, 0x0a, 0x09, 0x0a,
        0x07, 0x12, 0x05, 0x6c, 0x61, 0x74, 0x65, 0x72, 0x42, 0x01, 0xff, 0x52, 0x0c, 0x12,
        0x01, 0x54, 0x22, 0x07, 0x10, 0x09, 0x08, 0xff, 0x80, 0x80, 0x08,
    };
    const Bytes msgInfo{
        0x0a, 0x0c, 0x0a, 0x0a, 0x0a, 0x04, 0x1a, 0x02, 0x41, 0x42, 0x12, 0x02, 0x69, 0x64,
        0x0a, 0x09, 0x0a, 0x07, 0x12, 0x05, 0x6c, 0x61, 0x74, 0x65, 0x72,
    };
    const auto reply = protocol::parseRichUploadOidb(wire);
    REQUIRE(reply.has_value());
    CHECK(reply->uKey == "K");
    CHECK(reply->subUKey == "T");
    CHECK_FALSE(reply->fileExists);
    CHECK(reply->httpUrls == std::vector<std::string>{"http://1.2.3.4:80/"});
    CHECK(reply->subHttpUrls == std::vector<std::string>{"http://127.0.0.1:9/"});
    CHECK(reply->fileUuid == "id");
    CHECK(reply->fileSha1Hex == "AB");
    CHECK(reply->msgInfo == msgInfo);
    CHECK(reply->compatInner == Bytes{0xff});

    const Bytes noKey{0x22, 0x02, 0x12, 0x00};
    const auto alreadyExists = protocol::parseRichUploadOidb(noKey);
    REQUIRE(alreadyExists.has_value());
    CHECK(alreadyExists->fileExists);
}

TEST_CASE("Rich media distinguishes envelope errors, upload rejection and absent URL", "[rich_split]") {
    const Bytes badBody{0x22, 0x02, 0xff};
    const Bytes rejected{0x22, 0x07, 0x0a, 0x05, 0x10, 0x07, 0x1a, 0x01, 'x'};
    const Bytes failedEnvelope{0x18, 0x09, 0x2a, 0x01, 'z'};

    const auto invalid = protocol::parseRichUploadOidb(badBody);
    REQUIRE_FALSE(invalid.has_value());
    CHECK(invalid.error() == "oidb: bad body");
    const auto inner = protocol::parseRichUploadOidb(rejected);
    REQUIRE_FALSE(inner.has_value());
    CHECK(inner.error() == "NTV2 upload rejected (7): x");
    const auto outer = protocol::parseRichUploadOidb(failedEnvelope);
    REQUIRE_FALSE(outer.has_value());
    CHECK(outer.error() == "NTV2 upload OIDB result 9: z");
    const auto failedDownload = protocol::parseRichDownloadOidb(failedEnvelope);
    REQUIRE_FALSE(failedDownload.has_value());
    CHECK(failedDownload.error() == "NTV2 download OIDB result 9");
    const auto missing = protocol::parseRichDownloadOidb({});
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == "NTV2 download response did not include a URL");
}

TEST_CASE("Rich media download parses URL pieces and multiple rkeys without truncating TTL", "[rich_split]") {
    const Bytes download{
        0x22, 0x26, 0x1a, 0x24, 0x0a, 0x07, 0x26, 0x72, 0x6b, 0x65, 0x79, 0x3d, 0x78, 0x10,
        0xac, 0x02, 0x1a, 0x16, 0x0a, 0x0c, 0x65, 0x78, 0x61, 0x6d, 0x70, 0x6c, 0x65, 0x2e,
        0x74, 0x65, 0x73, 0x74, 0x12, 0x06, 0x2f, 0x64, 0x3f, 0x78, 0x3d, 0x31,
    };
    const auto url = protocol::parseRichDownloadOidb(download);
    REQUIRE(url.has_value());
    CHECK(url->url == "https://example.test/d?x=1&rkey=x");
    CHECK(url->rKeyParam == "&rkey=x");
    CHECK(url->ttlSeconds == 300);
    CHECK(protocol::ntImageDownloadUrl("id+/", "&rkey=k=", true) ==
          "https://multimedia.nt.qq.com.cn/download?appid=1407&fileid=id%2B%2F&rkey=k%3D");

    const Bytes rkeys{
        0x22, 0x1a, 0x22, 0x18, 0x0a, 0x0f, 0x0a, 0x01, 0x72, 0x10, 0x81, 0x80, 0x80, 0x80,
        0x10, 0x18, 0x08, 0x20, 0x09, 0x28, 0x14, 0x0a, 0x05, 0x0a, 0x01, 0x70, 0x28, 0x0a,
    };
    const auto keys = protocol::parseFetchRKeyOidb(rkeys);
    REQUIRE(keys.has_value());
    REQUIRE(keys->size() == 2);
    CHECK((*keys)[0].rkey == "r");
    CHECK((*keys)[0].ttlSeconds == 0x100000001ULL);
    CHECK((*keys)[0].storeId == 8);
    CHECK((*keys)[0].createTime == 9);
    CHECK((*keys)[0].type == 20);
    CHECK((*keys)[1].rkey == "p");
    CHECK((*keys)[1].type == 10);
    CHECK((*keys)[1].ttlSeconds == 0);
}

TEST_CASE("Rich media Highway extension preserves empty MsgInfo bodies and port fallback", "[rich_split]") {
    constexpr std::array<std::uint8_t, 8> msgInfo{0x0a, 0x02, 0x08, 0x07, 0x10, 0x01, 0x0a, 0x00};
    const Bytes ext{
        0x0a, 0x01, 0x46, 0x12, 0x01, 0x4b, 0x2a, 0x0e, 0x0a, 0x0c, 0x0a, 0x08, 0x08, 0x01,
        0x12, 0x04, 0x68, 0x6f, 0x73, 0x74, 0x10, 0x50, 0x32, 0x02, 0x08, 0x07, 0x32, 0x00,
        0x50, 0x80, 0x80, 0x40, 0x5a, 0x04, 0x0a, 0x02, 0xab, 0xcd,
    };
    CHECK(protocol::buildNtv2HighwayExt("F", "K", "aBcD", {"http://host:bad/p"}, msgInfo) == ext);
    const Bytes prefix(ext.begin(), ext.end() - 6);
    CHECK(protocol::buildNtv2HighwayExt("F", "K", "xx", {"http://host:bad/p"}, msgInfo) == prefix);
}

TEST_CASE("Rich media message elements wrap compatQMsg only for images", "[rich_split]") {
    const Bytes compat{0x22, 0x03, 0x1a, 0x01, 'p'};
    const Bytes msgInfo{0x0a, 0x00};

    // Images emit NotOnlineImage (4) / CustomFace (8) followed by CommonElem (53).
    const auto privImg = protocol::buildNtv2MessageElems(false, RichMediaKind::Image, compat, msgInfo);
    REQUIRE(privImg.size() == 2);
    CHECK(privImg[0][0] == 0x22);  // Elem field 4
    CHECK(privImg[1] == Bytes{0xaa, 0x03, 0x08, 0x08, 0x30, 0x12, 0x02, 0x0a, 0x00, 0x18, 0x0a});

    const auto grpImg = protocol::buildNtv2MessageElems(true, RichMediaKind::Image, compat, msgInfo);
    REQUIRE(grpImg.size() == 2);
    CHECK(grpImg[0][0] == 0x42);  // Elem field 8
    CHECK(grpImg[1] == Bytes{0xaa, 0x03, 0x08, 0x08, 0x30, 0x12, 0x02, 0x0a, 0x00, 0x18, 0x14});

    // Record and Video never wrap compatQMsg into NotOnlineImage / CustomFace.
    const auto privRec = protocol::buildNtv2MessageElems(false, RichMediaKind::Record, compat, msgInfo);
    REQUIRE(privRec.size() == 1);
    CHECK(privRec[0] == Bytes{0xaa, 0x03, 0x08, 0x08, 0x30, 0x12, 0x02, 0x0a, 0x00, 0x18, 0x0c});

    const auto grpRec = protocol::buildNtv2MessageElems(true, RichMediaKind::Record, compat, msgInfo);
    REQUIRE(grpRec.size() == 1);
    CHECK(grpRec[0] == Bytes{0xaa, 0x03, 0x08, 0x08, 0x30, 0x12, 0x02, 0x0a, 0x00, 0x18, 0x16});

    const auto privVid = protocol::buildNtv2MessageElems(false, RichMediaKind::Video, compat, msgInfo);
    REQUIRE(privVid.size() == 1);
    CHECK(privVid[0] == Bytes{0xaa, 0x03, 0x08, 0x08, 0x30, 0x12, 0x02, 0x0a, 0x00, 0x18, 0x0b});

    const auto grpVid = protocol::buildNtv2MessageElems(true, RichMediaKind::Video, compat, msgInfo);
    REQUIRE(grpVid.size() == 1);
    CHECK(grpVid[0] == Bytes{0xaa, 0x03, 0x08, 0x08, 0x30, 0x12, 0x02, 0x0a, 0x00, 0x18, 0x15});

    // Private voice compat extraction validates field 4 (RichText.ptt).
    const auto okCompat = protocol::extractRecordRichTextCompat(compat);
    REQUIRE(okCompat.has_value());
    CHECK(*okCompat == compat);
    CHECK(protocol::extractRecordRichTextCompat({})->empty());
    CHECK_FALSE(protocol::extractRecordRichTextCompat(Bytes{0x22, 0x00}).has_value());
    CHECK_FALSE(protocol::extractRecordRichTextCompat(Bytes{0x0a, 0x01, 'x'}).has_value());
    CHECK_FALSE(protocol::extractRecordRichTextCompat(Bytes{0x22, 0x05, 0x01}).has_value());
}

TEST_CASE("probeImage recognizes WebP VP8X, VP8, and VP8L containers", "[rich_split]") {
    // VP8X: 320x240 (stored as 319=0x00013f, 239=0x0000ef)
    Bytes vp8x{
        'R', 'I', 'F', 'F', 0x16, 0x00, 0x00, 0x00, 'W', 'E', 'B', 'P',
        'V', 'P', '8', 'X', 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x3f, 0x01, 0x00, 0xef, 0x00, 0x00
    };
    const auto pX = protocol::probeImage(vp8x);
    REQUIRE(pX.has_value());
    CHECK(pX->format == 1002);
    CHECK(pX->extension == "webp");
    CHECK(pX->width == 320);
    CHECK(pX->height == 240);

    // VP8 (lossy): 640x480
    Bytes vp8{
        'R', 'I', 'F', 'F', 0x16, 0x00, 0x00, 0x00, 'W', 'E', 'B', 'P',
        'V', 'P', '8', ' ', 0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x9d, 0x01, 0x2a, 0x80, 0x02, 0xe0, 0x01
    };
    const auto pV = protocol::probeImage(vp8);
    REQUIRE(pV.has_value());
    CHECK(pV->format == 1002);
    CHECK(pV->extension == "webp");
    CHECK(pV->width == 640);
    CHECK(pV->height == 480);

    // VP8L (lossless): 16x8 (width-1=15, height-1=7)
    const std::uint32_t bits = 15U | (7U << 14);
    Bytes vp8l{
        'R', 'I', 'F', 'F', 0x11, 0x00, 0x00, 0x00, 'W', 'E', 'B', 'P',
        'V', 'P', '8', 'L', 0x05, 0x00, 0x00, 0x00, 0x2f,
        static_cast<std::uint8_t>(bits & 0xffU),
        static_cast<std::uint8_t>((bits >> 8) & 0xffU),
        static_cast<std::uint8_t>((bits >> 16) & 0xffU),
        static_cast<std::uint8_t>((bits >> 24) & 0xffU),
    };
    const auto pL = protocol::probeImage(vp8l);
    REQUIRE(pL.has_value());
    CHECK(pL->format == 1002);
    CHECK(pL->extension == "webp");
    CHECK(pL->width == 16);
    CHECK(pL->height == 8);
}

TEST_CASE("describeVideo parses MP4 moov/mvhd/tkhd metadata and survives corrupt input", "[rich_split]") {
    auto pushBe32 = [](Bytes& out, std::uint32_t v) {
        out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xffU));
        out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xffU));
        out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xffU));
        out.push_back(static_cast<std::uint8_t>(v & 0xffU));
    };
    auto makeBox = [&](const char type[4], const Bytes& payload) {
        Bytes box;
        pushBe32(box, static_cast<std::uint32_t>(8 + payload.size()));
        box.insert(box.end(), type, type + 4);
        box.insert(box.end(), payload.begin(), payload.end());
        return box;
    };

    // mvhd v0: timescale=1000, duration=12345 -> 12s
    Bytes mvhd(20, 0);
    mvhd[12] = 0x00; mvhd[13] = 0x00; mvhd[14] = 0x03; mvhd[15] = 0xe8;
    mvhd[16] = 0x00; mvhd[17] = 0x00; mvhd[18] = 0x30; mvhd[19] = 0x39;

    // tkhd v0: width=1280 (16.16) at offset 76, height=720 (16.16) at offset 80
    Bytes tkhd(84, 0);
    tkhd[76] = 0x05; tkhd[77] = 0x00; // 1280
    tkhd[80] = 0x02; tkhd[81] = 0xd0; // 720

    Bytes trakPayload = makeBox("tkhd", tkhd);
    Bytes moovPayload = makeBox("mvhd", mvhd);
    auto trakBox = makeBox("trak", trakPayload);
    moovPayload.insert(moovPayload.end(), trakBox.begin(), trakBox.end());

    Bytes mp4 = makeBox("ftyp", Bytes{'i', 's', 'o', 'm'});
    auto moovBox = makeBox("moov", moovPayload);
    mp4.insert(mp4.end(), moovBox.begin(), moovBox.end());

    const auto parsed = protocol::describeVideo(mp4, "clip.mp4", 0);
    CHECK(parsed.width == 1280);
    CHECK(parsed.height == 720);
    CHECK(parsed.durationSeconds == 12);

    // Caller-supplied duration takes precedence
    const auto overrideDur = protocol::describeVideo(mp4, "clip.mp4", 99);
    CHECK(overrideDur.width == 1280);
    CHECK(overrideDur.height == 720);
    CHECK(overrideDur.durationSeconds == 99);

    // Empty, non-MP4, and truncated boxes never crash
    const auto empty = protocol::describeVideo({}, "empty.mp4", 0);
    CHECK(empty.width == 0);
    CHECK(empty.height == 0);
    CHECK(empty.durationSeconds == 0);

    Bytes truncated{0x00, 0x00, 0x01, 0x00, 'm', 'o', 'o', 'v', 0x00, 0x00};
    const auto bad = protocol::describeVideo(truncated, "bad.mp4", 0);
    CHECK(bad.width == 0);
    CHECK(bad.height == 0);

    // Verify cover Highway command IDs
    CHECK(protocol::richHighwayCommandId(RichMediaKind::Video, false, true) == 1002U);
    CHECK(protocol::richHighwayCommandId(RichMediaKind::Video, true, true) == 1006U);
}

TEST_CASE("crypto::hashFile matches in-memory hashes for small and >0x98A000 files", "[rich_split]") {
    namespace crypto = deepsuki::qqnt::crypto;
    const auto dir = std::filesystem::temp_directory_path() / "deepsuki_hash_test";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    // Small file
    const auto smallPath = dir / "small.bin";
    Bytes small(12345);
    for (std::size_t i = 0; i < small.size(); ++i) small[i] = static_cast<std::uint8_t>((i * 31U) & 0xffU);
    {
        std::ofstream out(smallPath, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(small.data()), static_cast<std::streamsize>(small.size()));
    }
    const auto smallHash = crypto::hashFile(smallPath);
    REQUIRE(smallHash.has_value());
    CHECK(smallHash->size == small.size());
    CHECK(smallHash->md5 == crypto::md5(small));
    CHECK(smallHash->sha1 == crypto::sha1(small));
    CHECK(smallHash->md5First10m == crypto::md5(small));
    CHECK(smallHash->triSha1 == crypto::triSha1(small));

    // >0x98A000 file (10,002,432 + 4096 bytes)
    constexpr std::size_t kMd5First10m = 0x98A000U;
    const auto bigPath = dir / "big.bin";
    Bytes big(kMd5First10m + 4096U, 0x5AU);
    big[0] = 0x11U;
    big[kMd5First10m] = 0x22U;
    big.back() = 0x33U;
    {
        std::ofstream out(bigPath, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(big.data()), static_cast<std::streamsize>(big.size()));
    }
    const auto bigHash = crypto::hashFile(bigPath);
    REQUIRE(bigHash.has_value());
    CHECK(bigHash->size == big.size());
    CHECK(bigHash->md5 == crypto::md5(big));
    CHECK(bigHash->sha1 == crypto::sha1(big));
    CHECK(bigHash->md5First10m == crypto::md5(std::span<const std::uint8_t>(big.data(), kMd5First10m)));
    CHECK(bigHash->md5First10m != bigHash->md5);
    CHECK(bigHash->triSha1 == crypto::triSha1(big));

    std::filesystem::remove_all(dir, ec);
}
