#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

import deepsuki.qqnt.codec.tlv;

using namespace deepsuki::qqnt;

TEST_CASE("TLV lists preserve repeated tags and bound malformed inputs", "[codec][tlv]") {
    const std::array<std::uint8_t, 3> payload{1, 2, 3};
    const std::array<codec::TlvView, 3> entries{{
        {0x18, payload}, {0x18, {}}, {0x1e, payload}}};
    auto encoded = codec::encodeTlvList(entries);
    REQUIRE(encoded);
    const auto encodedSize = encoded->size();
    encoded->push_back(3); // A caller may have a trailer after the TLV list.
    const auto decoded = codec::parseTlvList(*encoded);
    REQUIRE(decoded);
    REQUIRE(decoded->entries.size() == 3);
    REQUIRE(decoded->consumed == encodedSize);
    REQUIRE(decoded->entries[0].tag == 0x18);
    REQUIRE(std::ranges::equal(decoded->entries[0].value, payload));
    REQUIRE(decoded->entries[1].tag == 0x18);
    REQUIRE(decoded->entries[1].value.empty());
    REQUIRE(decoded->entries[2].tag == 0x1e);

    const std::array<std::uint8_t, 1> shortCount{0};
    const auto truncatedCount = codec::parseTlvList(shortCount);
    REQUIRE_FALSE(truncatedCount);
    REQUIRE(truncatedCount.error() == codec::TlvError::Truncated);
    const std::array<std::uint8_t, 7> shortValue{0, 1, 0, 1, 0, 2, 0x55};
    const auto truncatedValue = codec::parseTlvList(shortValue);
    REQUIRE_FALSE(truncatedValue);
    REQUIRE(truncatedValue.error() == codec::TlvError::Truncated);
    const std::array<std::uint8_t, 2> excessiveCount{4, 1};
    const auto tooMany = codec::parseTlvList(excessiveCount);
    REQUIRE_FALSE(tooMany);
    REQUIRE(tooMany.error() == codec::TlvError::TooManyEntries);

    const std::vector<std::uint8_t> oversizedValue(65536, 0);
    const std::array<codec::TlvView, 1> oversized{{{1, oversizedValue}}};
    const auto tooLarge = codec::encodeTlvList(oversized);
    REQUIRE_FALSE(tooLarge);
    REQUIRE(tooLarge.error() == codec::TlvError::TooLarge);
    const std::vector<codec::TlvView> tooManyEntries(1025);
    REQUIRE_FALSE(codec::encodeTlvList(tooManyEntries));
    const std::vector<std::uint8_t> maxValue(65535, 0);
    const std::vector<codec::TlvView> bigList(17, codec::TlvView{1, maxValue});
    const auto totalTooLarge = codec::encodeTlvList(bigList);
    REQUIRE_FALSE(totalTooLarge);
    REQUIRE(totalTooLarge.error() == codec::TlvError::TooLarge);
}
