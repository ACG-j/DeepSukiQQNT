#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/device_identity.hpp"
#include "deepsuki/qqnt/session/session_store.hpp"

#include <cstdint>
#include <span>
#include <string>

import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.protocol.system_services;

using namespace deepsuki::qqnt;

namespace {

const DeviceIdentity kDevice{{0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
                              0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff}, "UnitDevice"};

std::string toHex(std::span<const std::uint8_t> bytes) {
    constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    for (const auto byte : bytes) {
        hex.push_back(digits[byte >> 4]);
        hex.push_back(digits[byte & 0x0f]);
    }
    return hex;
}

} // namespace

TEST_CASE("device generation preserves explicit and default names", "[device]") {
    const DeviceIdentity defaults;
    CHECK(defaults.guid == decltype(defaults.guid){});
    CHECK(defaults.deviceName == "DeepSuki-QQNT");

    const auto named = DeviceIdentity::generateRandom(kDevice.deviceName);
    REQUIRE(named);
    CHECK(named->deviceName == kDevice.deviceName);
    CHECK(named->guid != defaults.guid);

    const auto unnamed = DeviceIdentity::generateRandom("");
    REQUIRE(unnamed);
    CHECK(unnamed->deviceName == defaults.deviceName);

    const auto implicit = DeviceIdentity::generateRandom();
    REQUIRE(implicit);
    CHECK(implicit->deviceName == defaults.deviceName);
}

TEST_CASE("clearing session state keeps the stored device identity", "[device][session]") {
    session::SessionStore store;
    store.setDeviceIdentity(kDevice);
    store.setIdentity(1, "synthetic");
    store.clear();
    CHECK(store.uin() == 0);
    CHECK(store.uid().empty());
    CHECK(store.device().guid == kDevice.guid);
    CHECK(store.device().deviceName == kDevice.deviceName);
}

TEST_CASE("SsoInfoSync device registration matches baseline wire bytes", "[device][protocol]") {
    // ce99647 with a fixed request nonce and synthetic GUID/name.
    CHECK(toHex(protocol::buildSsoInfoSyncRequest(platform::ClientProfile::windows(), kDevice, 42)) ==
          "08df05102a20022800320a0a02080010001a02080042004a6c"
          "0a203030313132323333343435353636373738383939616162626363646465656666"
          "10001a0c392e392e31392d333531383420012884103223"
          "0a0a556e6974446576696365120a57696e646f77735f4e541a0022002a0577696e3332"
          "380040064800520408011001580060015204080010025a06080010001800");
    CHECK(toHex(protocol::buildSsoInfoSyncRequest(platform::ClientProfile::linuxLatest(), kDevice, 42, true)) ==
          "08df0d102a20022800320a0a02080010001a02080042004a76"
          "0a203030313132323333343435353636373738383939616162626363646465656666"
          "10001a0c332e322e33362d35353137332000288410321e"
          "0a0a556e697444657669636512054c696e75781a0022002a056c696e7578"
          "380040064801520408011001580060017204080010008001008801009001005204080010025a06080010001800");
}
