#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <vector>

import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.oidb;

namespace protocol = deepsuki::qqnt::protocol;
using Bytes = std::vector<std::uint8_t>;

TEST_CASE("OIDB preserves the payload, reserved field and wire errors", "[oidb]") {
    const Bytes body{0x08, 0x01};
    const Bytes wire{0x08, 0x81, 0x01, 0x10, 0x02, 0x22, 0x02, 0x08, 0x01, 0x60, 0x03};
    REQUIRE(protocol::encodeOidb(129, 2, body, 3) == wire);
    const auto decoded = protocol::decodeOidb(wire);
    REQUIRE(decoded);
    CHECK(decoded->body == body);
    CHECK(decoded->reserved == 3);
    const auto invalid = protocol::decodeOidb(Bytes{0x0a, 0x00});
    REQUIRE_FALSE(invalid);
    CHECK(invalid.error() == "oidb: bad command");
}

TEST_CASE("Highway session distinguishes missing replies and reads fixed32 addresses", "[highway]") {
    const auto empty = protocol::parseHighwaySessionResp({}, 42);
    REQUIRE_FALSE(empty);
    CHECK(empty.error() == "Empty HttpConn.0x6ff_501 response");
    const auto missing = protocol::parseHighwaySessionResp(Bytes{0x08, 0x01}, 42);
    REQUIRE_FALSE(missing);
    CHECK(missing.error() == "Missing field 1281 in HttpConn.0x6ff_501 response");

    const Bytes reply{0x8a, 0x50, 13, 0x1a, 11, 0x08, 5, 0x12, 7, 0x15, 192, 0, 2, 1, 0x18, 80};
    const auto parsed = protocol::parseHighwaySessionResp(reply, 42);
    REQUIRE(parsed);
    const auto& urls = parsed->serversByServiceType.at(5);
    REQUIRE(urls.size() == 1);
    CHECK(urls.front() == "192.0.2.1:80/cgi-bin/httpconn?htcmd=0x6FF0087&uin=42");
}
