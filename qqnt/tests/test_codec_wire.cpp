#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

import deepsuki.qqnt.codec.wire;

using namespace deepsuki::qqnt;

namespace {

std::span<const std::uint8_t> asBytes(std::string_view s) {
    return std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(s.data()),
                                         s.size());
}

std::string asString(std::span<const std::uint8_t> v) {
    return std::string(reinterpret_cast<const char*>(v.data()), v.size());
}

} // namespace

TEST_CASE("wire length prefixes roundtrip", "[codec][wire]") {
    codec::Writer w;
    w.pref32Incl(asBytes("abc"));
    w.pref16Incl(asBytes("de"));

    codec::Reader r(w.data());
    std::span<const std::uint8_t> a;
    REQUIRE(r.pref32Incl(a));
    REQUIRE(asString(a) == "abc");
    std::span<const std::uint8_t> b;
    REQUIRE(r.pref16Incl(b));
    REQUIRE(asString(b) == "de");
    REQUIRE(r.remaining() == 0);
}

TEST_CASE("wire reader rejects truncated fields without consuming input", "[codec][wire]") {
    const std::array<std::uint8_t, 4> bytes{0, 0, 0, 8};
    for (std::size_t size = 0; size < 4; ++size) {
        codec::Reader reader(std::span<const std::uint8_t>(bytes.data(), size));
        std::uint32_t value = 99;
        REQUIRE_FALSE(reader.u32(value));
        REQUIRE(reader.pos() == 0);
        REQUIRE(value == 99);
        REQUIRE_FALSE(reader.seek(size + 1));
        REQUIRE(reader.pos() == 0);
    }
    codec::Reader short16(std::span<const std::uint8_t>(bytes.data(), 1));
    std::uint16_t value16 = 99;
    REQUIRE_FALSE(short16.u16(value16));
    REQUIRE(short16.pos() == 0);
    REQUIRE(value16 == 99);

    codec::Reader shortBody(bytes);
    std::span<const std::uint8_t> view;
    REQUIRE_FALSE(shortBody.pref32Incl(view));
    REQUIRE(shortBody.pos() == 0);
    std::string text;
    REQUIRE_FALSE(shortBody.str32(text));
    REQUIRE(shortBody.pos() == 0);

    const std::array<std::uint8_t, 2> pref16{0, 6};
    codec::Reader shortBody16(pref16);
    REQUIRE_FALSE(shortBody16.pref16Incl(view));
    REQUIRE(shortBody16.pos() == 0);
}
