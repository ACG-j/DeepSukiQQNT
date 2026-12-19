#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.codec.wire;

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

TEST_CASE("SSO12 head matches the documented layout", "[codec][sso]") {
    codec::Sso12Options options;
    options.sequence = 0x11223344;
    options.subAppId = 537291048;
    options.command = "wtlogin.trans_emp";
    options.guidHex = std::string(32, 'a');
    options.version = "9.9.19-35184";
    options.traceParent = "01-0123456789abcdef0123456789abcdef-0123456789abcdef-01";
    options.secInfo.extra = std::vector<std::uint8_t>{0xde, 0xad, 0xbe, 0xef};
    options.tgt = std::vector<std::uint8_t>{0x74, 0x67, 0x74};

    const auto head = codec::buildSso12Head(options);
    codec::Reader r(head);

    std::int32_t seq = 0;
    std::int32_t subAppId = 0;
    std::int32_t magic = 0;
    std::uint8_t marker = 0;
    REQUIRE(r.i32(seq));
    REQUIRE(r.i32(subAppId));
    REQUIRE(r.i32(magic));
    REQUIRE(seq == options.sequence);
    REQUIRE(subAppId == options.subAppId);
    REQUIRE(magic == 2052);
    std::span<const std::uint8_t> markerRest;
    REQUIRE(r.raw(10, markerRest));
    for (const auto b : markerRest) {
        REQUIRE(b == 0);
    }
    REQUIRE(r.u8(marker));
    REQUIRE(marker == 0x02);
    REQUIRE(r.u8(marker));
    REQUIRE(marker == 0);

    std::span<const std::uint8_t> tgt;
    REQUIRE(r.pref32Incl(tgt));
    REQUIRE(asString(tgt) == "tgt");

    std::span<const std::uint8_t> command;
    REQUIRE(r.pref32Incl(command));
    REQUIRE(asString(command) == options.command);

    std::span<const std::uint8_t> cookies;
    REQUIRE(r.pref32Incl(cookies));
    REQUIRE(cookies.empty());

    std::span<const std::uint8_t> guid;
    REQUIRE(r.pref32Incl(guid));
    REQUIRE(asString(guid) == options.guidHex);

    std::span<const std::uint8_t> empty;
    REQUIRE(r.pref32Incl(empty));
    REQUIRE(empty.empty());

    std::uint16_t versionPrefix = 0;
    REQUIRE(r.u16(versionPrefix));
    REQUIRE(versionPrefix == 2 + options.version.size());
    std::span<const std::uint8_t> version;
    REQUIRE(r.raw(versionPrefix - 2, version));
    REQUIRE(asString(version) == options.version);

    std::span<const std::uint8_t> reserved;
    REQUIRE(r.pref32Incl(reserved));
    codec::ProtoReader pr(reserved);
    std::uint32_t field = 0;
    std::uint32_t wireType = 0;
    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 12);
    std::string reservedIdentifier;
    REQUIRE(pr.readString(reservedIdentifier));
    REQUIRE(reservedIdentifier == options.guidHex);
    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 15);
    std::span<const std::uint8_t> trace;
    REQUIRE(pr.readBytes(trace));
    REQUIRE(asString(trace) == options.traceParent);

    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 24);
    std::span<const std::uint8_t> secInfoBytes;
    REQUIRE(pr.readBytes(secInfoBytes));
    codec::ProtoReader sec(secInfoBytes);
    REQUIRE(sec.nextField(field, wireType));
    REQUIRE(field == 3);
    std::span<const std::uint8_t> extra;
    REQUIRE(sec.readBytes(extra));
    REQUIRE(extra.size() == 4);
    REQUIRE(extra[0] == 0xde);
    REQUIRE(extra[3] == 0xef);
    REQUIRE(pr.done());
}

TEST_CASE("SSO security fields retain their protocol meanings", "[codec][sso]") {
    codec::SecInfo info;
    info.sign = {0x53};
    info.token = {0x54, 0x54};
    info.extra = {0x45, 0x45, 0x45};
    const auto encoded = codec::buildSecInfoBytes(info);
    codec::ProtoReader reader(encoded);
    std::uint32_t field = 0, wire = 0;
    for (const auto& [expectedField, expected] :
         {std::pair{1U, info.sign}, std::pair{2U, info.token}, std::pair{3U, info.extra}}) {
        REQUIRE(reader.nextField(field, wire));
        REQUIRE(field == expectedField);
        REQUIRE(wire == 2);
        std::span<const std::uint8_t> bytes;
        REQUIRE(reader.readBytes(bytes));
        REQUIRE(std::equal(bytes.begin(), bytes.end(), expected.begin(), expected.end()));
    }
    REQUIRE(reader.done());
}

TEST_CASE("SSO13 head carries the command and a trace parent", "[codec][sso]") {
    codec::SecInfo security;
    security.sign = {0x53};
    security.extra = {0x45};
    const auto head = codec::buildSso13Head(
        "Heartbeat.Alive", "01-0123456789abcdef0123456789abcdef-0123456789abcdef-01", security);
    codec::Reader r(head);
    std::span<const std::uint8_t> command;
    REQUIRE(r.pref32Incl(command));
    REQUIRE(asString(command) == "Heartbeat.Alive");
    std::span<const std::uint8_t> cookies;
    REQUIRE(r.pref32Incl(cookies));
    REQUIRE(cookies.empty());
    std::span<const std::uint8_t> reserved;
    REQUIRE(r.pref32Incl(reserved));

    codec::ProtoReader pr(reserved);
    std::uint32_t field = 0;
    std::uint32_t wireType = 0;
    std::uint64_t number = 0;
    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 9);
    REQUIRE(pr.readVarint(number));
    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 11);
    REQUIRE(pr.readVarint(number));
    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 15);
    std::span<const std::uint8_t> trace;
    REQUIRE(pr.readBytes(trace));
    REQUIRE(asString(trace) ==
            "01-0123456789abcdef0123456789abcdef-0123456789abcdef-01");
    for (const auto expected : {19U, 20U, 21U}) {
        REQUIRE(pr.nextField(field, wireType));
        REQUIRE(field == expected);
        REQUIRE(pr.readVarint(number));
        REQUIRE(number == (expected == 21 ? 2 : 0));
    }
    REQUIRE(pr.nextField(field, wireType));
    REQUIRE(field == 24);
    std::span<const std::uint8_t> secured;
    REQUIRE(pr.readBytes(secured));
    REQUIRE(std::ranges::equal(secured, codec::buildSecInfoBytes(security)));
    REQUIRE(pr.done());
}

TEST_CASE("SSO response with a zlib payload parses", "[codec][sso]") {
    std::vector<std::uint8_t> payload(300);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<std::uint8_t>(i * 7);
    }
    const auto compressed = codec::zlibDeflate(payload);
    REQUIRE(!compressed.empty());

    codec::Writer head;
    head.i32(0x11223344);
    head.i32(0);
    head.pref32Incl({});  // extra
    head.pref32Incl(asBytes("wtlogin.trans_emp"));
    head.pref32Incl({});  // cookies
    head.i32(1);          // dataFlag: zlib
    head.pref32Incl({});  // reserve

    const auto frame = codec::buildSsoFrame(head.data(), compressed);
    auto resp = codec::parseSsoResponse(frame);
    REQUIRE(resp.has_value());
    REQUIRE(resp->sequence == 0x11223344);
    REQUIRE(resp->retcode == 0);
    REQUIRE(resp->command == "wtlogin.trans_emp");
    REQUIRE(resp->dataFlag == 1);
    REQUIRE(resp->payload == payload);
}

TEST_CASE("SSO response rejects unsupported data flags", "[codec][sso]") {
    codec::Writer head;
    head.i32(1);
    head.i32(0);
    head.pref32Incl({});
    head.pref32Incl(asBytes("example"));
    head.pref32Incl({});
    head.i32(2);
    head.pref32Incl({});
    const auto frame = codec::buildSsoFrame(head.data(), asBytes("payload"));
    REQUIRE_FALSE(codec::parseSsoResponse(frame).has_value());
}

TEST_CASE("SSO zlib inflation has a bounded output", "[codec][sso]") {
    const std::vector<std::uint8_t> oversized(16 * 1024 * 1024 + 1, 0);
    const auto compressed = codec::zlibDeflate(oversized);
    REQUIRE(!compressed.empty());
    const auto inflated = codec::zlibInflate(compressed);
    REQUIRE_FALSE(inflated.has_value());
}
