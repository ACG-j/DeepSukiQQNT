#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

#include "deepsuki/qqnt/crypto/secp192k1.hpp"
#include "deepsuki/qqnt/protocol/system_services.hpp"
#include "deepsuki/qqnt/session/session_store.hpp"

#include "deepsuki/qqnt/wtlogin/login_reply.hpp"
#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "deepsuki/qqnt/codec/tlv.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"

using namespace deepsuki::qqnt;

TEST_CASE("system service protobuf codecs and extended login session import", "[protocol][session]") {
    platform::ClientProfile profile;
    session::DeviceIdentity dev;
    dev.guid = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    dev.deviceName = "UnitDevice";

    const auto syncReq = protocol::buildSsoInfoSyncRequest(profile, dev, 42);
    REQUIRE_FALSE(syncReq.empty());

    codec::ProtoWriter syncResp;
    syncResp.nestedField(7, [](codec::ProtoWriter& r) { r.stringFieldAlways(2, "register success"); }, true);
    auto parsedSync = protocol::parseSsoInfoSyncResponse(syncResp.data());
    REQUIRE(parsedSync);
    REQUIRE(parsedSync->registered);

    codec::ProtoWriter failSync;
    failSync.nestedField(7, [](codec::ProtoWriter& r) { r.stringFieldAlways(2, "denied"); }, true);
    auto parsedFail = protocol::parseSsoInfoSyncResponse(failSync.data());
    REQUIRE(parsedFail);
    REQUIRE_FALSE(parsedFail->registered);
    REQUIRE(parsedFail->message == "denied");

    // Login09 TLV 0x146 failure error info
    codec::Writer err146;
    err146.u32(1024);
    err146.u16(5);
    err146.raw(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>("Title"), 5));
    err146.u16(3);
    err146.raw(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>("Msg"), 3));
    const std::array<codec::TlvView, 1> errTlvs{{{0x146, err146.data()}}};
    auto encErr = codec::encodeTlvList(errTlvs);
    REQUIRE(encErr);
    codec::Writer failPayload;
    failPayload.u16(9);
    failPayload.u8(2);
    failPayload.raw(*encErr);
    auto failure = wtlogin::parseLogin09Failure(failPayload.data());
    REQUIRE(failure);
    REQUIRE(failure->retcode == 2);
    REQUIRE(failure->errorInfo);
    REQUIRE(failure->errorInfo->title == "Title");
    REQUIRE(failure->errorInfo->message == "Msg");
}

TEST_CASE("55173 SsoInfoSync encodes user and automatic registration", "[protocol][session]") {
    const bool userTriggered = GENERATE(false, true);
    session::DeviceIdentity device;
    const auto request = protocol::buildSsoInfoSyncRequest(
        platform::ClientProfile::linuxLatest(), device, 42, userTriggered);
    codec::ProtoReader root(request);
    std::uint32_t field = 0, wire = 0, syncFlag = 0;
    std::span<const std::uint8_t> registerInfo;
    while (root.nextField(field, wire)) {
        if (field == 1) {
            REQUIRE(wire == 0);
            REQUIRE(root.readU32(syncFlag));
        } else if (field == 9) {
            REQUIRE(wire == 2);
            REQUIRE(root.readBytes(registerInfo));
        } else {
            REQUIRE(root.skipField(wire));
        }
    }
    REQUIRE(root.done());
    CHECK(syncFlag == 1759);
    REQUIRE_FALSE(registerInfo.empty());

    codec::ProtoReader reg(registerInfo);
    std::array<std::int64_t, 19> values;
    values.fill(-1);
    std::span<const std::uint8_t> silentInfo;
    while (reg.nextField(field, wire)) {
        if (wire == 0 && field < values.size()) {
            std::uint32_t value = 0;
            REQUIRE(reg.readU32(value));
            values[field] = value;
        } else if (field == 14) {
            REQUIRE(wire == 2);
            REQUIRE(reg.readBytes(silentInfo));
        } else {
            REQUIRE(reg.skipField(wire));
        }
    }
    REQUIRE(reg.done());
    CHECK(values[4] == (userTriggered ? 0 : 1));
    CHECK(values[9] == (userTriggered ? 1 : 0));
    CHECK(values[16] == 0);
    CHECK(values[17] == 0);
    CHECK(values[18] == 0);
    const std::array<std::uint8_t, 4> silentDefaults{8, 0, 16, 0};
    CHECK(std::ranges::equal(silentInfo, silentDefaults));
}
