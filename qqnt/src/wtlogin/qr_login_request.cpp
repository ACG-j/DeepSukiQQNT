#include <limits>
#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "deepsuki/qqnt/crypto/secp192k1.hpp"
#include "deepsuki/qqnt/platform/profile.hpp"
#include "sensitive_vector.hpp"

#include "request_envelope.hpp"
#include "deepsuki/qqnt/crypto/tea.hpp"

namespace deepsuki::qqnt::wtlogin {
namespace {

using codec::Writer;
using detail::SensitiveVector;
using detail::validProfile;
using detail::wrapWtLogin;
using detail::writeStr16;

std::span<const std::uint8_t> bytesOf(std::string_view value) {
    return {reinterpret_cast<const std::uint8_t*>(value.data()), value.size()};
}

} // namespace

std::expected<std::vector<std::uint8_t>, std::string>
buildWtLogin09(const platform::ClientProfile& profile,
               const TransEmp31Request& attempt,
               std::uint32_t uin,
               std::span<const codec::TlvView> tlvs) {
    if (!validProfile(profile)) return std::unexpected("wtlogin09: invalid client profile");
    auto encoded = codec::encodeTlvList(tlvs);
    if (!encoded) return std::unexpected("wtlogin09: invalid TLV list");
    SensitiveVector encodedSecret{std::move(*encoded)};
    Writer body;
    body.u16(9);
    body.raw(encodedSecret.bytes);
    SensitiveVector plain{body.take()};
    return wrapWtLogin(profile, attempt, 0x810, uin, plain.bytes);
}

std::expected<std::vector<std::uint8_t>, std::string>
buildQrLogin09(const platform::ClientProfile& profile,
               const TransEmp31Request& attempt,
               std::uint32_t uin,
               std::span<const std::uint8_t, 16> guid,
               std::span<const std::uint8_t> a1,
               std::span<const std::uint8_t> noPicSig,
               std::span<const std::uint8_t, 16> tgtgtKey) {
    if (!validProfile(profile)) return std::unexpected("qrlogin09: invalid client profile");
    if (a1.empty() || noPicSig.empty() || a1.size() > 4096 || noPicSig.size() > 4096) {
        return std::unexpected("qrlogin09: invalid login material");
    }

    // Nested device TLVs are encrypted under the caller's temporary TGTGT key.
    Writer appInfo;
    appInfo.i32(profile.appId);
    writeStr16(appInfo, profile.packageVersion);
    writeStr16(appInfo, profile.apkSignature);

    Writer deviceInfo;
    for (int i = 0; i < 9; ++i) deviceInfo.u8(0);
    std::string_view deviceInfoName;
    switch (profile.tlv128Name) {
        case platform::Tlv128Name::OsName:
            deviceInfoName = profile.osName;
            break;
        case platform::Tlv128Name::DeviceName:
            deviceInfoName = profile.deviceName;
            break;
        case platform::Tlv128Name::Empty:
            break;
    }
    writeStr16(deviceInfo, deviceInfoName);
    deviceInfo.u16(static_cast<std::uint16_t>(guid.size()));
    deviceInfo.raw(guid);
    deviceInfo.u16(0);
    const std::array<std::uint8_t, 12> emptyDeviceFields{};
    const std::array<codec::TlvView, 4> nested{{
        {0x16e, bytesOf(profile.deviceName)}, {0x147, appInfo.data()},
        {0x128, deviceInfo.data()}, {0x124, emptyDeviceFields}}};
    auto encodedNested = codec::encodeTlvList(nested);
    if (!encodedNested) return std::unexpected("qrlogin09: invalid device TLVs");
    SensitiveVector nestedPlain{std::move(*encodedNested)};
    const auto encryptedDevice = crypto::teaEncrypt(nestedPlain.bytes, tgtgtKey);

    Writer sigMaps;
    sigMaps.u8(0);
    sigMaps.u32(profile.miscBitmap);
    sigMaps.u32(profile.subSigMap);
    sigMaps.u8(0);
    Writer package;
    package.u16(0);
    writeStr16(package, profile.packageName);
    Writer identity;
    identity.u16(0);
    identity.u32(profile.ssoVersion);
    identity.u32(0);
    identity.u32(8001);
    identity.u32(uin);
    identity.u16(0);
    identity.u16(0);
    Writer network;
    network.u16(0);
    writeStr16(network, profile.networkName);
    network.u16(0);
    network.u16(0);
    Writer sdk;
    sdk.u8(1);
    sdk.u32(0);
    writeStr16(sdk, profile.wtloginSdkVersion);
    Writer app;
    app.u16(0);
    app.u32(profile.ssoVersion);
    app.i32(profile.appId);
    app.i32(profile.subAppId);
    app.u32(profile.wtloginAppClientVersion);
    app.u32(profile.mainSigMap);
    const std::array<std::uint8_t, 1> zeroFlag{0};
    const std::array<std::uint8_t, 6> challenge{0, 1, 13, 0, 0, 1};
    const std::array<std::uint8_t, 1> loginMode{5};
    Writer client;
    client.u32(19);
    writeStr16(client, "basicim");

    const std::array<codec::TlvView, 15> entries{{
        {0x106, a1}, {0x144, encryptedDevice}, {0x116, sigMaps.data()},
        {0x142, package.data()}, {0x145, guid}, {0x18, identity.data()},
        {0x141, network.data()}, {0x177, sdk.data()}, {0x191, zeroFlag},
        {0x100, app.data()}, {0x107, challenge}, {0x318, {}},
        {0x16a, noPicSig}, {0x166, loginMode}, {0x521, client.data()}}};
    return buildWtLogin09(profile, attempt, uin, entries);
}

std::expected<std::vector<std::uint8_t>, std::string>
buildQrLogin09FromConfirmation(const platform::ClientProfile& profile,
                               const TransEmp31Request& attempt,
                               std::span<const std::uint8_t, 16> guid,
                               const QrPollResult::Confirmation& confirmation) {
    if (confirmation.uin > std::numeric_limits<std::uint32_t>::max() ||
        confirmation.tlv1e.size() != 16) {
        return std::unexpected("qrlogin09: invalid confirmation material");
    }
    const std::span<const std::uint8_t, 16> tgtgtKey(confirmation.tlv1e.data(), 16);
    return buildQrLogin09(profile, attempt, static_cast<std::uint32_t>(confirmation.uin),
                          guid, confirmation.tlv18, confirmation.tlv19, tgtgtKey);
}

} // namespace deepsuki::qqnt::wtlogin
