#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <vector>

#ifdef DEEPSUKI_QQNT_MODULES
import deepsuki.qqnt.codec.mini_proto;
#else
#include "deepsuki/qqnt/codec/mini_proto.hpp"
#endif

using namespace deepsuki::qqnt::codec;

TEST_CASE("mini protobuf preserves scalar bytes and optional field presence", "[codec][proto]") {
    ProtoWriter writer;
    writer.varintField(1, 300);
    writer.fixed32Field(2, 0x12345678);
    writer.fixed64Field(3, 0x0123456789abcdef);
    writer.signedVarintField(4, -1);
    writer.varintFieldIfNonZero(5, 0);
    writer.boolFieldIfTrue(6, false);
    writer.bytesField(7, {});
    writer.stringField(8, "");
    writer.nestedField(9, [](ProtoWriter&) {});
    writer.stringFieldAlways(16, "");
    writer.nestedField(17, [](ProtoWriter&) {}, true);
    writer.nestedField(18, [](ProtoWriter& child) { child.boolField(1, false); });

    const std::vector<std::uint8_t> expected{
        0x08, 0xac, 0x02,
        0x15, 0x78, 0x56, 0x34, 0x12,
        0x19, 0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01,
        0x20, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01,
        0x82, 0x01, 0x00,
        0x8a, 0x01, 0x00,
        0x92, 0x01, 0x02, 0x08, 0x00};
    REQUIRE(writer.data() == expected);

    ProtoReader reader(expected);
    std::uint32_t field{}, wire{};
    for (const auto number : {1u, 2u, 3u, 4u, 16u, 17u, 18u}) {
        REQUIRE(reader.nextField(field, wire));
        CHECK(field == number);
        REQUIRE(reader.skipField(wire));
    }
    CHECK(reader.done());
    CHECK_FALSE(reader.nextField(field, wire));
    CHECK_FALSE(reader.failed());
}

TEST_CASE("mini protobuf rejects truncated fixed fields without resuming at a tag", "[codec][proto]") {
    const std::array<std::uint8_t, 3> input{0x0d, 0x08, 0x01};
    ProtoReader reader(input);
    std::uint32_t field{}, wire{}, value{42};
    REQUIRE(reader.nextField(field, wire));
    REQUIRE_FALSE(reader.readFixed32(value));
    CHECK(value == 42);
    CHECK(reader.failed());
    CHECK_FALSE(reader.done());
    CHECK_FALSE(reader.nextField(field, wire));
    CHECK_FALSE(reader.skipField(0));
    CHECK(field == 1);
    CHECK(wire == 5);
}
