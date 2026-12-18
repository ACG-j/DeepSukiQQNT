#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#ifdef DEEPSUKI_QQNT_MODULES
import deepsuki.qqnt.codec.tlv;
#else
#include "deepsuki/qqnt/codec/tlv.hpp"
#endif

using namespace deepsuki::qqnt::codec;

TEST_CASE("TLV views borrow each repeated value before the trailer", "[codec][tlv]") {
    const std::vector<std::uint8_t> input{
        0, 2, 0x12, 0x34, 0, 1, 0xaa, 0x12, 0x34, 0, 2, 0xbb, 0xcc, 0xff};
    const auto list = parseTlvList(input);
    REQUIRE(list);
    REQUIRE(list->entries.size() == 2);
    CHECK(list->consumed == input.size() - 1);
    CHECK(list->entries[0].value.data() == input.data() + 6);
    CHECK(list->entries[1].value.data() == input.data() + 11);
    const auto encoded = encodeTlvList(list->entries);
    REQUIRE(encoded);
    CHECK(*encoded == std::vector<std::uint8_t>(input.begin(), input.end() - 1));
}

TEST_CASE("TLV entry and byte limits are inclusive", "[codec][tlv]") {
    const std::vector<TlvView> emptyValues(1024);
    const auto counted = encodeTlvList(emptyValues);
    REQUIRE(counted);
    const auto list = parseTlvList(*counted);
    REQUIRE(list);
    CHECK(list->entries.size() == emptyValues.size());

    constexpr std::size_t limit = 1024 * 1024;
    const std::vector<std::uint8_t> value(65535, 0);
    std::vector<TlvView> entries(16, TlvView{1, value});
    // Leave room for the count, all headers and the first 15 full values.
    const auto lastSize = limit - 2 - 16 * 4 - 15 * value.size();
    entries.back().value = std::span(value).first(lastSize);
    const auto exact = encodeTlvList(entries);
    REQUIRE(exact);
    REQUIRE(exact->size() == limit);
    const auto decoded = parseTlvList(*exact);
    REQUIRE(decoded);
    CHECK(decoded->consumed == limit);
    CHECK(decoded->entries.front().value.size() == value.size());

    entries.back().value = std::span(value).first(lastSize + 1);
    const auto oversized = encodeTlvList(entries);
    REQUIRE_FALSE(oversized);
    CHECK(oversized.error() == TlvError::TooLarge);

    auto input = *exact;
    ++input[limit - lastSize - 1]; // Low byte of the final length.
    input.push_back(0);
    const auto rejected = parseTlvList(input);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error() == TlvError::TooLarge);
}
