#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>

import deepsuki.qqnt.codec.mini_proto;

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

TEST_CASE("mini protobuf writer/reader roundtrip", "[codec][proto]") {
    codec::ProtoWriter pb;
    pb.varintField(15, 300);
    pb.stringField(24, "xyz");

    codec::ProtoReader pr(pb.data());
    std::uint32_t field = 0;
    std::uint32_t wireType = 0;
    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 15);
    REQUIRE(wireType == 0);
    std::uint64_t value = 0;
    REQUIRE(pr.readVarint(value));
    REQUIRE(value == 300);

    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 24);
    REQUIRE(wireType == 2);
    std::span<const std::uint8_t> bytes;
    REQUIRE(pr.readBytes(bytes));
    REQUIRE(asString(bytes) == "xyz");
    REQUIRE(pr.done());
}

TEST_CASE("mini protobuf distinguishes end and invalid encodings without changing outputs", "[codec][proto]") {
    constexpr auto maxValue = std::numeric_limits<std::uint64_t>::max();
    constexpr auto maxField = (1U << 29) - 1;
    codec::ProtoWriter pb;
    pb.varintField(maxField, maxValue);
    codec::ProtoReader good(pb.data());
    std::uint32_t field = 0, wire = 9;
    std::uint64_t value = 99;
    REQUIRE(good.nextField(field, wire));
    REQUIRE(field == maxField);
    REQUIRE(wire == 0);
    REQUIRE(good.readVarint(value));
    CHECK(value == maxValue);
    CHECK(good.done());
    CHECK_FALSE(good.nextField(field, wire));
    CHECK_FALSE(good.failed());

    // Prefixes without a terminating byte must not look like a clean EOF.
    const std::array<std::uint8_t, 10> octets{255, 255, 255, 255, 255, 255, 255, 255, 255, 1};
    for (std::size_t n = 1; n < octets.size(); ++n) {
        codec::ProtoReader truncated(std::span<const std::uint8_t>(octets).first(n));
        value = 99;
        CHECK_FALSE(truncated.readVarint(value));
        CHECK(value == 99);
        CHECK_FALSE(truncated.done());
        CHECK(truncated.failed());
    }
    auto tooWide = octets;
    tooWide.back() = 2;
    codec::ProtoReader overflow(tooWide);
    CHECK_FALSE(overflow.readVarint(value));
    CHECK(value == 99);
    CHECK_FALSE(overflow.done());

    codec::ProtoWriter badField;
    badField.varintField(maxField + 1, 1);
    codec::ProtoReader invalidTag(badField.data());
    field = 17;
    wire = 2;
    CHECK_FALSE(invalidTag.nextField(field, wire));
    CHECK(field == 17);
    CHECK(wire == 2);
    CHECK_FALSE(invalidTag.done());
    CHECK(invalidTag.failed());

    // The byte by itself is a valid tag, but not after a failed length read.
    const std::array<std::uint8_t, 1> lengthWithoutBody{8};
    codec::ProtoReader missing(lengthWithoutBody);
    std::span<const std::uint8_t> view(octets);
    CHECK_FALSE(missing.readBytes(view));
    CHECK(view.size() == octets.size());
    CHECK_FALSE(missing.done());
    CHECK(missing.failed());
    CHECK_FALSE(missing.nextField(field, wire));
}
