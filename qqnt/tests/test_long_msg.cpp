#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

import deepsuki.qqnt.protocol.long_msg;

using namespace deepsuki::qqnt::protocol;
using Bytes = std::vector<std::uint8_t>;

TEST_CASE("long messages preserve routing and the last returned resource id", "[long_msg]") {
    Bytes request{0x0a, 10, 0x0a, 3, 0x12, 1, 'u', 0x12, 1, 'r', 0x18, 3,
                  0x7a, 8, 8, 4, 16, 1, 24, 6, 32, 0};
    CHECK(buildLongMsgRecvRequest(true, "u", "r") == request);
    request[11] = 1;
    CHECK(buildLongMsgRecvRequest(false, "u", "r") == request);

    const Bytes ack{0x12, 8, 0x1a, 1, 'a', 8, 1, 0x1a, 1, 'b'};
    CHECK(parseLongMsgSendResponse(ack) == "b");
    const auto missing = parseLongMsgSendResponse({});
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == "long message response did not include a res id");
}

TEST_CASE("long messages distinguish absent and invalid compressed payloads", "[long_msg]") {
    const auto missing = parseLongMsgRecvResponse({});
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == "long message response did not include a payload");

    const auto corrupt = parseLongMsgRecvResponse(Bytes{0x0a, 4, 0x22, 2, 0, 0});
    REQUIRE_FALSE(corrupt.has_value());
    CHECK(corrupt.error() == "gzip inflate failed");
}

TEST_CASE("long message gzip allows exactly 16 MiB", "[long_msg]") {
    Bytes plain(16U * 1024 * 1024, 'a');
    const auto decoded = gzipDecompress(gzipCompress(plain));
    REQUIRE(decoded.has_value());
    CHECK(*decoded == plain);
    plain.push_back('b');
    const auto oversized = gzipDecompress(gzipCompress(plain));
    REQUIRE_FALSE(oversized.has_value());
    CHECK(oversized.error() == "gzip payload exceeds 16 MiB");
}
