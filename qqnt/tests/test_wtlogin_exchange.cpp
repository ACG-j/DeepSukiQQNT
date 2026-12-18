#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#include "deepsuki/qqnt/crypto/secp192k1.hpp"
#include "deepsuki/qqnt/crypto/tea.hpp"
#include "deepsuki/qqnt/platform/profile.hpp"
#include "wtlogin_hex_fixture.hpp"

#include "deepsuki/qqnt/codec/tlv.hpp"
#include "deepsuki/qqnt/wtlogin/trans_emp.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"

using namespace deepsuki::qqnt;
using wtlogin_fixture::fixedFromHex;
using wtlogin_fixture::fromHex;
using wtlogin_fixture::safeFromHex;

TEST_CASE("wtlogin command 9 encodes a bounded caller-supplied TLV envelope", "[wtlogin][exchange]") {
    platform::ClientProfile profile;
    const auto guid = fixedFromHex<16>("00112233445566778899aabbccddeeff");
    auto attempt = wtlogin::buildTransEmp31(profile, guid, 1700000000);
    REQUIRE(attempt);
    // Tags and lengths are from the offline behavior oracle; values are
    // synthetic placeholders rather than reference implementation data.
    const std::array<std::uint16_t, 15> tags{
        0x106, 0x144, 0x116, 0x142, 0x145, 0x18, 0x141, 0x177,
        0x191, 0x100, 0x107, 0x318, 0x16a, 0x166, 0x521};
    const std::array<std::size_t, 15> lengths{
        16, 120, 10, 18, 16, 22, 15, 23, 1, 22, 6, 0, 16, 1, 13};
    std::vector<std::vector<std::uint8_t>> values;
    std::vector<codec::TlvView> tlvs;
    values.reserve(tags.size());
    tlvs.reserve(tags.size());
    for (std::size_t i = 0; i < tags.size(); ++i) {
        values.emplace_back(lengths[i], static_cast<std::uint8_t>(tags[i] & 0xff));
        tlvs.push_back({tags[i], values.back()});
    }
    auto packet = wtlogin::buildWtLogin09(profile, *attempt, 0, tlvs);
    REQUIRE(packet);
    REQUIRE(packet->size() == 452);
    REQUIRE(codec::loadBe16(packet->data() + 1) == packet->size());
    REQUIRE(codec::loadBe16(packet->data() + 3) == 8001);
    REQUIRE(codec::loadBe16(packet->data() + 5) == 0x810);
    REQUIRE(codec::loadBe32(packet->data() + 9) == 0);
    const std::span<const std::uint8_t> cipher(packet->data() + 75, packet->size() - 76);
    const auto plain = crypto::teaDecrypt(cipher, attempt->shareKey);
    REQUIRE(plain.size() == 363);
    REQUIRE(codec::loadBe16(plain.data()) == 9);
    const auto parsed = codec::parseTlvList(std::span<const std::uint8_t>(plain).subspan(2));
    REQUIRE(parsed);
    REQUIRE(parsed->entries.size() == tags.size());
    for (std::size_t i = 0; i < tags.size(); ++i) {
        REQUIRE(parsed->entries[i].tag == tags[i]);
        REQUIRE(parsed->entries[i].value.size() == lengths[i]);
        REQUIRE(std::equal(parsed->entries[i].value.begin(), parsed->entries[i].value.end(),
                           values[i].begin(), values[i].end()));
    }
    const std::vector<codec::TlvView> excessive(1025);
    REQUIRE_FALSE(wtlogin::buildWtLogin09(profile, *attempt, 0, excessive));
}

TEST_CASE("QR login command 9 matches the observed Windows TLV structure", "[wtlogin][exchange]") {
    platform::ClientProfile profile;
    const auto guid = fixedFromHex<16>("00112233445566778899aabbccddeeff");
    const auto key = fixedFromHex<16>("0102030405060708090a0b0c0d0e0f10");
    const std::array<std::uint8_t, 16> a1{0x21, 0x22};
    const std::array<std::uint8_t, 16> noPicSig{0x31, 0x32};
    auto attempt = wtlogin::buildTransEmp31(profile, guid, 1700000000);
    REQUIRE(attempt);
    auto packet = wtlogin::buildQrLogin09(profile, *attempt, 10001, guid, a1, noPicSig, key);
    REQUIRE(packet);
    REQUIRE(packet->size() == 452);
    REQUIRE(codec::loadBe16(packet->data() + 5) == 0x810);
    REQUIRE(codec::loadBe32(packet->data() + 9) == 10001);
    const std::span<const std::uint8_t> cipher(packet->data() + 75, packet->size() - 76);
    const auto plain = crypto::teaDecrypt(cipher, attempt->shareKey);
    REQUIRE(plain.size() == 363);
    REQUIRE(codec::loadBe16(plain.data()) == 9);
    auto list = codec::parseTlvList(std::span<const std::uint8_t>(plain).subspan(2));
    REQUIRE(list);
    const std::array<std::uint16_t, 15> tags{
        0x106, 0x144, 0x116, 0x142, 0x145, 0x18, 0x141, 0x177,
        0x191, 0x100, 0x107, 0x318, 0x16a, 0x166, 0x521};
    REQUIRE(list->entries.size() == tags.size());
    for (std::size_t i = 0; i < tags.size(); ++i) REQUIRE(list->entries[i].tag == tags[i]);
    REQUIRE(std::ranges::equal(list->entries[0].value, a1));
    REQUIRE(std::ranges::equal(list->entries[12].value, noPicSig));
    REQUIRE(std::ranges::equal(list->entries[4].value, guid));
    REQUIRE(std::ranges::equal(list->entries[2].value, fromHex("0000b7fffc0000000000")));
    REQUIRE(std::ranges::equal(list->entries[5].value,
                               fromHex("0000000000050000000000001f410000271100000000")));
    REQUIRE(std::ranges::equal(list->entries[9].value,
                               fromHex("0000000000055f5e164420066928000089700a1e10e0")));
    REQUIRE(std::ranges::equal(list->entries[10].value, fromHex("00010d000001")));
    REQUIRE(list->entries[11].value.empty());
    REQUIRE(std::ranges::equal(list->entries[13].value, fromHex("05")));
    REQUIRE(std::ranges::equal(list->entries[14].value, fromHex("0000001300076261736963696d")));

    const auto nestedPlain = crypto::teaDecrypt(list->entries[1].value, key);
    REQUIRE(nestedPlain.size() == 108);
    const auto nested = codec::parseTlvList(nestedPlain);
    REQUIRE(nested);
    REQUIRE(nested->entries.size() == 4);
    REQUIRE(nested->entries[0].tag == 0x16e);
    REQUIRE(std::string(nested->entries[0].value.begin(), nested->entries[0].value.end()) ==
            profile.deviceName);
    REQUIRE(nested->entries[1].tag == 0x147);
    REQUIRE(std::ranges::equal(nested->entries[1].value,
        fromHex("5f5e16440005322e302e30000e636f6d2e74656e63656e742e7171")));
    REQUIRE(nested->entries[2].tag == 0x128);
    auto expectedDevice = fromHex("000000000000000000000757696e646f77730010");
    expectedDevice.insert(expectedDevice.end(), guid.begin(), guid.end());
    expectedDevice.insert(expectedDevice.end(), {0, 0});
    REQUIRE(std::ranges::equal(nested->entries[2].value, expectedDevice));
    REQUIRE(nested->entries[3].tag == 0x124);
    REQUIRE(nested->entries[3].value.size() == 12);
    REQUIRE(std::ranges::all_of(nested->entries[3].value,
                                [](std::uint8_t value) { return value == 0; }));
    REQUIRE_FALSE(wtlogin::buildQrLogin09(profile, *attempt, 0, guid, {}, noPicSig, key));
    profile.deviceName.assign(1025, 'x');
    REQUIRE_FALSE(wtlogin::buildQrLogin09(profile, *attempt, 0, guid, a1, noPicSig, key));
}

TEST_CASE("55173 QR login encodes the platform-specific device name", "[wtlogin][exchange]") {
    auto profile = GENERATE(platform::ClientProfile::linuxLatest(), platform::ClientProfile::windowsLatest());
    profile.deviceName = "Fixture-Host";
    const auto guid = fixedFromHex<16>("00112233445566778899aabbccddeeff");
    const auto key = fixedFromHex<16>("0102030405060708090a0b0c0d0e0f10");
    const std::array<std::uint8_t, 16> a1{0x21, 0x22};
    const std::array<std::uint8_t, 16> noPicSig{0x31, 0x32};
    const auto attempt = wtlogin::buildTransEmp31(profile, guid, 1700000000);
    REQUIRE(attempt);
    const auto packet = wtlogin::buildQrLogin09(profile, *attempt, 10001, guid, a1, noPicSig, key);
    REQUIRE(packet);
    REQUIRE(packet->size() > 76);
    const std::span<const std::uint8_t> cipher(packet->data() + 75, packet->size() - 76);
    const auto plain = crypto::teaDecrypt(cipher, attempt->shareKey);
    REQUIRE(plain.size() > 2);
    const auto tlvs = codec::parseTlvList(std::span<const std::uint8_t>(plain).subspan(2));
    REQUIRE(tlvs);
    REQUIRE(tlvs->entries.size() == 15);
    REQUIRE(tlvs->entries[9].tag == 0x100);
    REQUIRE(tlvs->entries[9].value.size() == 22);
    CHECK(codec::loadBe32(tlvs->entries[9].value.data() + 14) == 13172);
    REQUIRE(tlvs->entries[1].tag == 0x144);
    const auto nestedPlain = crypto::teaDecrypt(tlvs->entries[1].value, key);
    const auto nested = codec::parseTlvList(nestedPlain);
    REQUIRE(nested);
    REQUIRE(nested->entries.size() == 4);
    REQUIRE(nested->entries[2].tag == 0x128);
    const auto name = profile.osName == "Linux" ? std::string_view(profile.deviceName) : std::string_view{};
    auto expected = std::vector<std::uint8_t>(9, 0);
    expected.insert(expected.end(), {0, static_cast<std::uint8_t>(name.size())});
    expected.insert(expected.end(), name.begin(), name.end());
    expected.insert(expected.end(), {0, 16});
    expected.insert(expected.end(), guid.begin(), guid.end());
    expected.insert(expected.end(), {0, 0});
    CHECK(std::ranges::equal(nested->entries[2].value, expected));
}

TEST_CASE("QR confirmation maps temporary fields into the login request", "[wtlogin][exchange]") {
    platform::ClientProfile profile;
    const auto guid = fixedFromHex<16>("00112233445566778899aabbccddeeff");
    auto attempt = wtlogin::buildTransEmp31(profile, guid, 1700000000);
    REQUIRE(attempt);
    wtlogin::QrPollResult::Confirmation confirmation;
    confirmation.uin = 10001;
    confirmation.tlv1e.assign(16, 0x1e);
    confirmation.tlv19.assign(16, 0x19);
    confirmation.tlv18.assign(16, 0x18);
    auto packet = wtlogin::buildQrLogin09FromConfirmation(profile, *attempt, guid, confirmation);
    REQUIRE(packet);
    REQUIRE(codec::loadBe32(packet->data() + 9) == 10001);
    const auto plain = crypto::teaDecrypt(
        std::span<const std::uint8_t>(packet->data() + 75, packet->size() - 76),
        attempt->shareKey);
    REQUIRE(plain.size() >= 2);
    const auto list = codec::parseTlvList(std::span<const std::uint8_t>(plain).subspan(2));
    REQUIRE(list);
    REQUIRE(list->entries.size() == 15);
    REQUIRE(std::ranges::equal(list->entries[0].value, confirmation.tlv18));
    REQUIRE(std::ranges::equal(list->entries[12].value, confirmation.tlv19));
    const std::span<const std::uint8_t, 16> key(confirmation.tlv1e.data(), 16);
    const auto nested = crypto::teaDecrypt(list->entries[1].value, key);
    REQUIRE(codec::parseTlvList(nested));

    confirmation.tlv1e.pop_back();
    REQUIRE_FALSE(wtlogin::buildQrLogin09FromConfirmation(profile, *attempt, guid, confirmation));
    confirmation.uin = std::uint64_t{1} << 32;
    REQUIRE_FALSE(wtlogin::buildQrLogin09FromConfirmation(profile, *attempt, guid, confirmation));
}

TEST_CASE("QR login command 9 matches reference plaintext", "[wtlogin][reference][.]") {
    std::array<std::string, 5> hex;
    for (auto& value : hex) REQUIRE(static_cast<bool>(std::cin >> value));
    const auto guidBytes = safeFromHex(hex[0]);
    const auto a1 = safeFromHex(hex[1]);
    const auto noPicSig = safeFromHex(hex[2]);
    const auto keyBytes = safeFromHex(hex[3]);
    const auto reference = safeFromHex(hex[4]);
    REQUIRE(guidBytes);
    REQUIRE(a1);
    REQUIRE(noPicSig);
    REQUIRE(keyBytes);
    REQUIRE(reference);
    REQUIRE(guidBytes->size() == 16);
    REQUIRE(keyBytes->size() == 16);
    REQUIRE(reference->size() >= 2);
    std::array<std::uint8_t, 16> guid{};
    std::array<std::uint8_t, 16> key{};
    std::copy(guidBytes->begin(), guidBytes->end(), guid.begin());
    std::copy(keyBytes->begin(), keyBytes->end(), key.begin());
    platform::ClientProfile profile;
    auto attempt = wtlogin::buildTransEmp31(profile, guid);
    REQUIRE(attempt);
    auto packet = wtlogin::buildQrLogin09(profile, *attempt, 0, guid, *a1, *noPicSig, key);
    REQUIRE(packet);
    REQUIRE(packet->size() > 76);
    const auto plain = crypto::teaDecrypt(
        std::span<const std::uint8_t>(packet->data() + 75, packet->size() - 76),
        attempt->shareKey);
    REQUIRE(plain.size() >= 2);
    REQUIRE(codec::loadBe16(plain.data()) == 9);
    REQUIRE(codec::loadBe16(reference->data()) == 9);
    const auto actual = codec::parseTlvList(std::span<const std::uint8_t>(plain).subspan(2));
    const auto expected = codec::parseTlvList(std::span<const std::uint8_t>(*reference).subspan(2));
    REQUIRE(actual);
    REQUIRE(expected);
    REQUIRE(actual->entries.size() == expected->entries.size());
    for (std::size_t i = 0; i < actual->entries.size(); ++i) {
        REQUIRE(actual->entries[i].tag == expected->entries[i].tag);
        bool same = false;
        if (actual->entries[i].tag == 0x144) {
            const auto actualNested = crypto::teaDecrypt(actual->entries[i].value, key);
            const auto expectedNested = crypto::teaDecrypt(expected->entries[i].value, key);
            same = !actualNested.empty() && actualNested == expectedNested;
        } else {
            same = std::ranges::equal(actual->entries[i].value, expected->entries[i].value);
        }
        // Compare a boolean to avoid writing material to test output on failure.
        REQUIRE(same);
    }
}
