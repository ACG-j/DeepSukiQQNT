#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "deepsuki/qqnt/crypto/tea.hpp"
#include "deepsuki/qqnt/wtlogin/trans_emp.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"

using namespace deepsuki::qqnt;

namespace {

constexpr std::int32_t kAppId = 0x12345678;

std::vector<std::uint8_t> confirmationReply(std::span<const std::uint8_t> tlvBytes) {
    constexpr std::uint16_t kHeaderSize = 43;
    const auto bodySize = static_cast<std::uint16_t>(kHeaderSize + 7 + 12 + tlvBytes.size());
    codec::Writer reply;
    reply.u8(0);
    reply.u8(0);
    reply.u16(bodySize);
    reply.u8(0);
    reply.u8(2);
    reply.u16(bodySize);
    reply.u16(0x12);
    reply.raw(std::array<std::uint8_t, kHeaderSize - 5>{});
    reply.u16(0);
    reply.i32(kAppId);
    reply.u8(0); // confirmed
    reply.i64(0x100000002); // exercises the 64-bit UIN field
    reply.u32(0);
    reply.raw(tlvBytes);
    return reply.take();
}

} // namespace

TEST_CASE("trans_emp poll distinguishes invalid, missing and malformed confirmation TLVs", "[trans_split]") {
    const std::array<std::uint8_t, 22> good{
        0, 4, 0, 0x19, 0, 1, 0x29, 0, 0x77, 0, 0, // unknown empty TLV is ignored
        0, 0x18, 0, 2, 0x28, 0x38, 0, 0x1e, 0, 1, 0x2e};
    auto checkError = [](std::span<const std::uint8_t> tlvs, std::string_view error) {
        const auto result = wtlogin::parseTransEmp12Code2d(confirmationReply(tlvs), kAppId);
        REQUIRE_FALSE(result);
        CHECK(result.error() == error);
    };
    SECTION("the selected tags are order independent and preserve their bytes") {
        const auto result = wtlogin::parseTransEmp12Code2d(confirmationReply(good), kAppId);
        REQUIRE(result);
        CHECK(result->state == wtlogin::QrPollState::Confirmed);
        REQUIRE(result->confirmation);
        CHECK(result->confirmation->uin == 0x100000002);
        CHECK(result->confirmation->tlv1e == std::vector<std::uint8_t>{0x2e});
        CHECK(result->confirmation->tlv19 == std::vector<std::uint8_t>{0x29});
        CHECK(result->confirmation->tlv18 == std::vector<std::uint8_t>{0x28, 0x38});
    }
    SECTION("duplicating a selected tag fails even when both values are nonempty") {
        auto duplicate = good;
        duplicate[8] = 0x19;
        duplicate[10] = 1;
        std::vector<std::uint8_t> withValue(duplicate.begin(), duplicate.end());
        withValue.insert(withValue.begin() + 11, 0x39);
        checkError(withValue, "trans_emp12: invalid confirmation TLV");
    }
    SECTION("an empty required tag is invalid; a different tag is missing") {
        auto empty = good;
        empty[20] = 0;
        checkError(std::span(empty).first(21), "trans_emp12: invalid confirmation TLV");
        auto missing = good;
        missing[18] = 0x55;
        checkError(missing, "trans_emp12: missing confirmation TLV");
    }
    SECTION("a declared TLV value that runs off the end is malformed") {
        checkError(std::span(good).first(21), "trans_emp12: malformed confirmation TLV");
    }
}

TEST_CASE("trans_emp 0x12 preserves a maximum-length opaque signature and wraps the timestamp", "[trans_split]") {
    const platform::ClientProfile profile;
    const std::array<std::uint8_t, 16> guid{1, 2, 3, 4};
    const auto attempt = wtlogin::buildTransEmp31(profile, guid, 1700000000);
    REQUIRE(attempt);
    std::vector<std::uint8_t> signature(1024);
    for (std::size_t i = 0; i < signature.size(); ++i) signature[i] = static_cast<std::uint8_t>(i);

    const auto request = wtlogin::buildTransEmp12(profile, *attempt, signature, 0x100000002);
    REQUIRE(request);
    REQUIRE(request->size() > 76);
    CHECK(codec::loadBe16(request->data() + 1) == request->size());
    CHECK(codec::loadBe16(request->data() + 5) == 0x0812);
    const auto plain = crypto::teaDecrypt(std::span(*request).subspan(75, request->size() - 76), attempt->shareKey);
    REQUIRE(plain.size() == 69 + signature.size() + 14);
    CHECK(codec::loadBe16(plain.data() + 1) == plain.size() - 14);
    CHECK(codec::loadBe32(plain.data() + 14) == 2);
    CHECK(codec::loadBe16(plain.data() + 67) == signature.size());
    CHECK(std::ranges::equal(std::span(plain).subspan(69, signature.size()), signature));
    CHECK(plain.back() == 3);

    signature.push_back(0);
    const auto oversized = wtlogin::buildTransEmp12(profile, *attempt, signature, 0x100000002);
    REQUIRE_FALSE(oversized);
    CHECK(oversized.error() == "trans_emp12: invalid QR session signature length");
}
