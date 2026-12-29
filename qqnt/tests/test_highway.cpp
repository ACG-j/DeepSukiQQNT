#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.crypto.hash;
import deepsuki.qqnt.highway.frame;

using namespace deepsuki::qqnt;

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

TEST_CASE("UploadFrameStream generates frames on demand matching buildUploadFrames", "[highway]") {
    const std::vector<std::uint8_t> file{'a', 'b', 'c', 'd', 'e'};
    const std::vector<std::uint8_t> ticket{1, 2, 3};
    const std::vector<std::uint8_t> info{4};
    const std::vector<std::uint8_t> sig{5, 6};

    const auto expected = highway::buildUploadFrames("fixture", 6, 7, ticket, info, sig, file, 2);
    highway::UploadFrameStream stream("fixture", 6, 7, ticket, info, sig, file, 2);
    REQUIRE(stream.frameCount() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(stream.buildFrame(i) == expected[i]);
    }
    CHECK(stream.buildFrame(expected.size()).empty());

    const auto expectedEmpty = highway::buildUploadFrames("fixture", 6, 7, ticket, info, sig, {}, 2);
    highway::UploadFrameStream emptyStream("fixture", 6, 7, ticket, info, sig, {}, 2);
    REQUIRE(emptyStream.frameCount() == 1);
    CHECK(emptyStream.buildFrame(0) == expectedEmpty[0]);
    emptyStream.cleanse();
}
