#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/platform/profile.hpp"

using namespace deepsuki::qqnt::platform;

TEST_CASE("Profile factories preserve OS-specific negotiation and independent values", "[profile]") {
    const auto defaults = ClientProfile::windows();
    CHECK(defaults.tlv128Name == Tlv128Name::OsName);
    CHECK_FALSE(defaults.usesRegisterProxyOnlineFields);

    const auto win = ClientProfile::windowsLatest();
    CHECK(win.tlv128Name == Tlv128Name::Empty);
    CHECK(win.usesRegisterProxyOnlineFields);

    auto linuxProfile = ClientProfile::linuxLatest();
    CHECK(linuxProfile.tlv128Name == Tlv128Name::DeviceName);
    CHECK(linuxProfile.usesRegisterProxyOnlineFields);
    CHECK(linuxProfile.ntSsoVersion == 19);
    CHECK(linuxProfile.qua == ClientProfile::linux().qua);
    linuxProfile.deviceName = "modified";
    CHECK(ClientProfile::linuxLatest().deviceName == defaults.deviceName);

    const auto mac = ClientProfile::macos();
    CHECK(mac.kernel == "Darwin");
    CHECK(mac.vendorOs == "mac");
    CHECK(mac.tlv128Name == Tlv128Name::OsName);
}
