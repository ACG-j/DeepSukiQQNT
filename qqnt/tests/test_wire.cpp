#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#ifdef DEEPSUKI_QQNT_MODULES
import deepsuki.qqnt.codec.wire;
#else
#include "deepsuki/qqnt/codec/wire.hpp"
#endif

using namespace deepsuki::qqnt::codec;

TEST_CASE("wire integers use network byte order", "[codec][wire]") {
    Writer writer;
    writer.u16(0x1234);
    writer.u32(0x89abcdef);
    writer.i32(-2);
    writer.i64(0x0123456789abcdef);
    const std::vector<std::uint8_t> bytes{
        0x12, 0x34, 0x89, 0xab, 0xcd, 0xef, 0xff, 0xff, 0xff, 0xfe,
        0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef};
    REQUIRE(writer.data() == bytes);

    Reader reader(bytes);
    std::uint16_t shortValue{};
    std::uint32_t word{};
    std::int32_t signedWord{};
    REQUIRE(reader.u16(shortValue));
    CHECK(shortValue == 0x1234);
    REQUIRE(reader.u32(word));
    CHECK(word == 0x89abcdef);
    REQUIRE(reader.i32(signedWord));
    CHECK(signedWord == -2);
    REQUIRE(reader.remaining() == 8);
    CHECK(loadBe64(reader.tail().data()) == 0x0123456789abcdef);
}

TEST_CASE("wire inclusive lengths count the prefix but string lengths do not", "[codec][wire]") {
    const std::array<std::uint8_t, 2> payload{0x41, 0};
    Writer writer;
    writer.pref16Incl(payload);
    writer.pref32Incl(payload);
    writer.str32({"A\0", 2});
    writer.pref16Incl({});
    writer.pref32Incl({});
    writer.str32({});
    const std::vector<std::uint8_t> expected{
        0, 4, 0x41, 0, 0, 0, 0, 6, 0x41, 0, 0, 0, 0, 2, 0x41, 0,
        0, 2, 0, 0, 0, 4, 0, 0, 0, 0};
    REQUIRE(writer.data() == expected);
}

TEST_CASE("wire invalid lengths leave the cursor and borrowed or owned output intact", "[codec][wire]") {
    for (const std::vector<std::uint8_t>& bytes : {
             std::vector<std::uint8_t>{0xaa, 0},                 // Partial prefix.
             std::vector<std::uint8_t>{0xaa, 0, 1},              // Below 16-bit prefix size.
             std::vector<std::uint8_t>{0xaa, 0, 0, 0, 3},        // Below 32-bit prefix size.
             std::vector<std::uint8_t>{0xaa, 0, 0, 0, 6, 0xbb}}) { // Partial payload.
        Reader reader(bytes);
        REQUIRE(reader.seek(1));
        auto view = std::span{bytes}.first(1);
        std::string text = "keep";
        std::vector<std::uint8_t> copy{0xcc};
        CHECK_FALSE(reader.pref16Incl(view));
        CHECK(reader.pos() == 1);
        CHECK_FALSE(reader.pref32Incl(view));
        CHECK(reader.pos() == 1);
        CHECK(view.data() == bytes.data());
        CHECK(view.size() == 1);
        CHECK_FALSE(reader.pref32Incl(copy));
        CHECK(reader.pos() == 1);
        CHECK(copy == std::vector<std::uint8_t>{0xcc});
        CHECK_FALSE(reader.pref32Incl(text));
        CHECK(reader.pos() == 1);
        CHECK_FALSE(reader.str32(text));
        CHECK(reader.pos() == 1);
        CHECK(text == "keep");
    }
}
