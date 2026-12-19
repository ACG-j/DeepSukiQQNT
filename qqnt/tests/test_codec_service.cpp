#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <vector>

import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.wire;
import deepsuki.qqnt.crypto.tea;

using namespace deepsuki::qqnt;

TEST_CASE("P13 service frame roundtrips", "[codec][service]") {
    std::vector<std::uint8_t> inner(64, 0x11);
    const auto frame = codec::buildServiceFrame(codec::ServiceProtocol::Protocol13,
                                                codec::EncryptType::None, "10001", 7, inner);
    auto parsed = codec::parseServiceFrame(frame);
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->protocol == codec::ServiceProtocol::Protocol13);
    REQUIRE(parsed->encrypt == codec::EncryptType::None);
    REQUIRE(parsed->uin == "10001");
    REQUIRE(parsed->layout == "request13");
    REQUIRE(parsed->cipher == inner);
}

TEST_CASE("P12 empty-encrypt frame decrypts with the zero key", "[codec][service]") {
    std::vector<std::uint8_t> inner(80, 0x22);
    const auto frame = codec::buildServiceFrame(codec::ServiceProtocol::Protocol12,
                                                codec::EncryptType::Empty, "0", 0, inner);
    auto parsed = codec::parseServiceFrame(frame);
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->protocol == codec::ServiceProtocol::Protocol12);
    REQUIRE(parsed->encrypt == codec::EncryptType::Empty);
    REQUIRE(parsed->layout == "request12-nod2");
    REQUIRE(parsed->uin == "0");

    auto decrypted = codec::decryptServicePayload(*parsed, crypto::kZeroTeaKey);
    REQUIRE(decrypted.has_value());
    REQUIRE(*decrypted == inner);
}

TEST_CASE("P12 authenticated frame carries the length-prefixed D2 ticket", "[codec][service]") {
    const std::array<std::uint8_t, 16> key{1, 2, 3};
    const std::vector<std::uint8_t> ticket{0x21, 0x32, 0x43, 0x54, 0x65};
    const std::vector<std::uint8_t> payload{0x71, 0x72, 0x73};
    const auto frame = codec::buildServiceFrame(codec::ServiceProtocol::Protocol12,
                                                codec::EncryptType::D2Key, "0", 0,
                                                payload, key, ticket);
    REQUIRE(frame.size() > 13);
    REQUIRE(codec::loadBe32(frame.data() + 9) == ticket.size() + 4);
    const auto parsed = codec::parseServiceFrame(frame);
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->layout == "request12");
    REQUIRE(parsed->d2 == ticket);
    const auto decrypted = codec::decryptServicePayload(*parsed, key);
    REQUIRE(decrypted.has_value());
    REQUIRE(*decrypted == payload);

    REQUIRE(codec::buildServiceFrame(codec::ServiceProtocol::Protocol13,
                                     codec::EncryptType::D2Key, "0", 0,
                                     payload, key, ticket).empty());
    REQUIRE(codec::buildServiceFrame(codec::ServiceProtocol::Protocol12,
                                     codec::EncryptType::Empty, "0", 0,
                                     payload, key, ticket).empty());
    const std::vector<std::uint8_t> oversized(4097, 0);
    REQUIRE(codec::buildServiceFrame(codec::ServiceProtocol::Protocol12,
                                     codec::EncryptType::D2Key, "0", 0,
                                     payload, key, oversized).empty());
}
