module;

module deepsuki.qqnt.wtlogin.request_envelope;
import std;
import deepsuki.qqnt.crypto.secp192k1;
import deepsuki.qqnt.crypto.tea;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.codec.wire;
import deepsuki.qqnt.wtlogin.qr_attempt;

import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::wtlogin::detail {

using codec::Writer;

bool validProfile(const platform::ClientProfile& profile) {
    constexpr std::size_t maxText = 1024;
    return profile.appId > 0 && profile.subAppId > 0 &&
           profile.wtloginAppClientVersion <= 65535 &&
           profile.version.size() <= maxText && profile.deviceName.size() <= maxText &&
           profile.packageName.size() <= maxText && profile.packageVersion.size() <= maxText &&
           profile.apkSignature.size() <= maxText && profile.osName.size() <= maxText &&
           profile.networkName.size() <= maxText && profile.wtloginSdkVersion.size() <= maxText;
}

std::span<const std::uint8_t> resolveServerPub(const platform::ClientProfile& profile) {
    if (!profile.wtloginServerPublicKey.empty()) {
        return profile.wtloginServerPublicKey;
    }
    return crypto::kQQWtLoginServerPub;
}

constexpr std::uint32_t kDefaultWtLoginPubNo = 13172U;

void writeWtLoginPrefix(codec::Writer& payload,
                        std::uint16_t command,
                        std::uint32_t uin,
                        const platform::ClientProfile& profile) {
    payload.u16(8001);
    payload.u16(command);
    payload.u16(0);
    payload.u32(uin);
    payload.u8(0x03);
    payload.u8(0x87);
    payload.u8(0x00);
    payload.u32(profile.ntSsoVersion);
    payload.u32(kDefaultWtLoginPubNo);
    payload.u32(0);
}

std::expected<std::vector<std::uint8_t>, std::string>
wrapWtLogin(const platform::ClientProfile& profile, const TransEmp31Request& attempt,
            std::uint16_t command, std::uint32_t uin, std::span<const std::uint8_t> plain) {
    if (plain.size() > 65535 - 100) {
        return std::unexpected("wtlogin: payload too large");
    }
    auto publicKey = crypto::Secp192K1::packCompressedPublic(attempt.clientPrivate);
    if (!publicKey) return std::unexpected("wtlogin: invalid ephemeral key");
    auto shared = crypto::Secp192K1::sharedKey(attempt.clientPrivate, resolveServerPub(profile));
    if (!shared || CRYPTO_memcmp(shared->data(), attempt.shareKey.data(), shared->size()) != 0) {
        return std::unexpected("wtlogin: inconsistent ephemeral key");
    }

    Writer encHead;
    encHead.u8(0x01);
    encHead.u8(0x01);
    encHead.raw(attempt.randomKey);
    encHead.u16(0x102);
    encHead.u16(static_cast<std::uint16_t>(publicKey->size()));
    encHead.raw(*publicKey);

    const auto cipher = crypto::teaEncrypt(plain, *shared);
    Writer payload;
    writeWtLoginPrefix(payload, command, uin, profile);
    payload.raw(encHead.data());
    payload.raw(cipher);
    payload.u8(0x03);

    Writer packet;
    packet.u8(0x02);
    packet.u16(static_cast<std::uint16_t>(payload.size() + 3));
    packet.raw(payload.data());
    return packet.take();
}

void writeStr16(Writer& w, std::string_view s) {
    w.u16(static_cast<std::uint16_t>(s.size()));
    w.raw(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(s.data()), s.size()));
}

} // namespace deepsuki::qqnt::wtlogin::detail
