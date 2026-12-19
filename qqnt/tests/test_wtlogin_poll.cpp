#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "deepsuki/qqnt/crypto/secp192k1.hpp"
#include "deepsuki/qqnt/platform/profile.hpp"
#include "test_vectors.hpp"
#include "wtlogin_hex_fixture.hpp"

#include "deepsuki/qqnt/wtlogin/trans_emp.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"
#include "deepsuki/qqnt/crypto/tea.hpp"

using namespace deepsuki::qqnt;
using wtlogin_fixture::fixedFromHex;

TEST_CASE("trans_emp 0x12 polling reuses the QR attempt and session signature", "[wtlogin][poll]") {
    platform::ClientProfile profile;
    const auto guid = fixedFromHex<16>("00112233445566778899aabbccddeeff");
    const std::array<std::uint8_t, 24> signature{1, 2, 3, 4};
    auto attempt = wtlogin::buildTransEmp31(profile, guid, 1700000000);
    REQUIRE(attempt);
    auto poll = wtlogin::buildTransEmp12(profile, *attempt, signature, 1700000001);
    REQUIRE(poll);
    REQUIRE(poll->size() == 196);
    REQUIRE(codec::loadBe16(poll->data() + 1) == poll->size());
    REQUIRE(poll->back() == 0x03);
    REQUIRE(std::equal(attempt->randomKey.begin(), attempt->randomKey.end(), poll->begin() + 30));
    auto expectedPublic = crypto::Secp192K1::packCompressedPublic(attempt->clientPrivate);
    REQUIRE(expectedPublic);
    REQUIRE(std::equal(expectedPublic->begin(), expectedPublic->end(), poll->begin() + 50));

    const std::span<const std::uint8_t> cipher(poll->data() + 75, poll->size() - 76);
    const auto plain = crypto::teaDecrypt(cipher, attempt->shareKey);
    REQUIRE(plain.size() == 107);
    REQUIRE(codec::loadBe32(plain.data() + 3) == static_cast<std::uint32_t>(profile.appId));
    REQUIRE(codec::loadBe32(plain.data() + 14) == 1700000001);
    REQUIRE(codec::loadBe16(plain.data() + 21) == 0x12);
    REQUIRE(codec::loadBe16(plain.data() + 67) == signature.size());
    REQUIRE(std::equal(signature.begin(), signature.end(), plain.begin() + 69));
    REQUIRE(std::all_of(plain.begin() + 93, plain.end() - 1,
                        [](std::uint8_t b) { return b == 0; }));
    REQUIRE(plain.back() == 0x03);

    REQUIRE_FALSE(wtlogin::buildTransEmp12(profile, *attempt, {}, 1700000001));
    const std::vector<std::uint8_t> oversized(1025, 0);
    REQUIRE_FALSE(wtlogin::buildTransEmp12(profile, *attempt, oversized, 1700000001));
    attempt->shareKey[0] ^= 1;
    REQUIRE_FALSE(wtlogin::buildTransEmp12(profile, *attempt, signature, 1700000001));
}

TEST_CASE("trans_emp 0x12 maps status responses and rejects malformed data", "[wtlogin][poll]") {
    static_assert(!std::is_copy_constructible_v<wtlogin::QrPollResult::Confirmation>);
    const auto makeResponse = [](std::uint8_t status, std::size_t headerSize,
                                 std::int32_t appId, std::span<const std::uint8_t> extra) {
        codec::Writer body;
        body.u8(2);
        body.u16(0);
        body.u16(0x12);
        while (body.size() < headerSize) body.u8(0);
        body.u16(0);
        body.i32(appId);
        body.u8(status);
        body.raw(extra);
        codec::Writer wrapper;
        wrapper.u8(0);
        wrapper.u8(0);
        auto bodyBytes = body.take();
        bodyBytes[1] = static_cast<std::uint8_t>(bodyBytes.size() >> 8);
        bodyBytes[2] = static_cast<std::uint8_t>(bodyBytes.size());
        wrapper.u16(static_cast<std::uint16_t>(bodyBytes.size()));
        wrapper.u8(0);
        wrapper.raw(bodyBytes);
        return wrapper.take();
    };
    constexpr std::int32_t appId = 1600001604;
    for (const auto [code, expected] : {
             std::pair{std::uint8_t{0x11}, wtlogin::QrPollState::Expired},
             std::pair{std::uint8_t{0x30}, wtlogin::QrPollState::WaitingForScan},
             std::pair{std::uint8_t{0x35}, wtlogin::QrPollState::WaitingForConfirmation},
             std::pair{std::uint8_t{0x36}, wtlogin::QrPollState::Cancelled},
             std::pair{std::uint8_t{0x90}, wtlogin::QrPollState::Invalid}}) {
        const auto response = makeResponse(code, 43, appId, {});
        const auto parsed = wtlogin::parseTransEmp12Code2d(response, appId);
        REQUIRE(parsed);
        REQUIRE(parsed->state == expected);
        REQUIRE_FALSE(parsed->confirmation);
    }
    codec::Writer fixture;
    fixture.i64(10001); // placeholder UIN
    fixture.u32(0);
    fixture.u16(3);
    for (const std::uint16_t tag : {std::uint16_t{0x1e}, std::uint16_t{0x19},
                                    std::uint16_t{0x18}}) {
        fixture.u16(tag);
        fixture.u16(1);
        fixture.u8(static_cast<std::uint8_t>(tag));
    }
    fixture.u8(3);
    const auto confirmed = makeResponse(0, 39, appId, fixture.data());
    const auto parsed = wtlogin::parseTransEmp12Code2d(confirmed, appId);
    REQUIRE(parsed);
    REQUIRE(parsed->state == wtlogin::QrPollState::Confirmed);
    REQUIRE(parsed->confirmation);
    REQUIRE(parsed->confirmation->uin == 10001);
    REQUIRE(parsed->confirmation->tlv1e == std::vector<std::uint8_t>{0x1e});
    REQUIRE(parsed->confirmation->tlv19 == std::vector<std::uint8_t>{0x19});
    REQUIRE(parsed->confirmation->tlv18 == std::vector<std::uint8_t>{0x18});

    // The local V2 behavioral oracle also accepted a 1024-tag synthetic
    // response and selected exactly these three tags from it.
    codec::Writer oracleFixture;
    oracleFixture.i64(10001);
    oracleFixture.u32(0);
    oracleFixture.u16(1024);
    for (std::uint16_t tag = 0; tag < 1024; ++tag) {
        oracleFixture.u16(tag);
        oracleFixture.u16(2);
        oracleFixture.u16(tag);
    }
    oracleFixture.u8(3);
    const auto oracleResponse = makeResponse(0, 43, appId, oracleFixture.data());
    const auto oracleParsed = wtlogin::parseTransEmp12Code2d(oracleResponse, appId);
    REQUIRE(oracleParsed);
    REQUIRE(oracleParsed->confirmation);
    REQUIRE(oracleParsed->confirmation->uin == 10001);
    REQUIRE((oracleParsed->confirmation->tlv1e == std::vector<std::uint8_t>{0, 0x1e}));
    REQUIRE((oracleParsed->confirmation->tlv19 == std::vector<std::uint8_t>{0, 0x19}));
    REQUIRE((oracleParsed->confirmation->tlv18 == std::vector<std::uint8_t>{0, 0x18}));

    REQUIRE_FALSE(wtlogin::parseTransEmp12Code2d(confirmed, appId + 1));
    REQUIRE_FALSE(wtlogin::parseTransEmp12Code2d(makeResponse(0xfe, 43, appId, {}), appId));
    REQUIRE_FALSE(wtlogin::parseTransEmp12Code2d(makeResponse(0, 43, appId, {}), appId));
    const auto incomplete = std::span<const std::uint8_t>(fixture.data()).first(fixture.size() - 3);
    REQUIRE_FALSE(wtlogin::parseTransEmp12Code2d(makeResponse(0, 43, appId, incomplete), appId));
    auto malformed = makeResponse(0x30, 43, appId, {});
    malformed[3] = 0xff;
    REQUIRE_FALSE(wtlogin::parseTransEmp12Code2d(malformed, appId));
    malformed = makeResponse(0x30, 43, appId, {});
    malformed[9] = 0x31;
    REQUIRE_FALSE(wtlogin::parseTransEmp12Code2d(malformed, appId));

    const auto priv = fixedFromHex<24>(testdata::kReplyClientPriv);
    const auto shareKey = crypto::Secp192K1::sharedKey(priv, crypto::kQQWtLoginServerPub);
    REQUIRE(shareKey);
    const auto enc0Plain = makeResponse(0x30, 43, appId, {});
    const auto enc0Cipher = crypto::teaEncrypt(enc0Plain, *shareKey);
    codec::Writer wtReply;
    wtReply.u8(0x02);
    wtReply.u16(static_cast<std::uint16_t>(17 + enc0Cipher.size()));
    wtReply.u16(8001);
    wtReply.u16(0x0812);
    wtReply.u16(0);
    wtReply.u32(0);
    wtReply.u8(0);
    wtReply.u8(0); // encrypt type 0 (single-layer shareKey TEA)
    wtReply.u8(0); // state 0
    wtReply.raw(enc0Cipher);
    wtReply.u8(0x03);
    auto wtBytes = wtReply.take();
    const auto dec0 = wtlogin::decryptTransEmpCode2d(wtBytes, priv);
    REQUIRE(dec0);
    const auto dec0Parsed = wtlogin::parseTransEmp12Code2d(*dec0, appId);
    REQUIRE(dec0Parsed);
    REQUIRE(dec0Parsed->state == wtlogin::QrPollState::WaitingForScan);
    wtBytes[15] = 1; // unsupported non-zero state for encType 0
    REQUIRE_FALSE(wtlogin::decryptTransEmpCode2d(wtBytes, priv));
}
