#include <openssl/rand.h>

#include <ctime>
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

#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "request_envelope.hpp"
#include "deepsuki/qqnt/crypto/tea.hpp"

namespace deepsuki::qqnt::wtlogin {
namespace {

using codec::ProtoWriter;
using codec::Writer;
using detail::resolveServerPub;
using detail::SensitiveVector;
using detail::validProfile;
using detail::wrapWtLogin;
using detail::writeStr16;
using detail::writeWtLoginPrefix;

void writeTlv(Writer& w, std::uint16_t tag, std::span<const std::uint8_t> value) {
    w.u16(tag);
    w.u16(static_cast<std::uint16_t>(value.size()));
    w.raw(value);
}

std::vector<std::uint8_t> buildQrTlvs(const platform::ClientProfile& profile,
                                      std::span<const std::uint8_t, 16> guid) {
    ProtoWriter devinfo;
    devinfo.stringFieldAlways(1, profile.osName);
    devinfo.stringFieldAlways(2, profile.deviceName);
    ProtoWriter geninfo;
    geninfo.varintField(6, 1);
    ProtoWriter qrext;
    qrext.bytesField(1, devinfo.data());
    qrext.bytesField(4, geninfo.data());
    const auto qrextBytes = qrext.take();

    Writer tlvs;
    tlvs.u16(7);

    Writer v16;
    v16.u32(0);
    v16.i32(profile.appId);
    v16.i32(profile.subAppId);
    v16.raw(guid);
    writeStr16(v16, profile.packageName);
    writeStr16(v16, profile.packageVersion);
    writeStr16(v16, profile.apkSignature);
    writeTlv(tlvs, 0x16, v16.data());

    Writer v1b;
    v1b.u32(0);
    v1b.u32(0);
    v1b.u32(3);
    v1b.u32(4);
    v1b.u32(72);
    v1b.u32(2);
    v1b.u32(2);
    v1b.u16(0);
    writeTlv(tlvs, 0x1B, v1b.data());

    Writer v1d;
    v1d.u8(0x00);
    v1d.u32(profile.miscBitmap);
    v1d.u32(0);
    v1d.u8(0);
    writeTlv(tlvs, 0x1D, v1d.data());

    writeTlv(tlvs, 0x33, guid);

    Writer v35;
    v35.u32(profile.ntSsoVersion);
    writeTlv(tlvs, 0x35, v35.data());

    Writer v66;
    v66.u32(profile.ntSsoVersion);
    writeTlv(tlvs, 0x66, v66.data());

    writeTlv(tlvs, 0xD1, qrextBytes);
    return tlvs.take();
}

} // namespace

std::expected<TransEmp31Request, std::string>
buildTransEmp31(const platform::ClientProfile& profile,
                std::span<const std::uint8_t, 16> guid,
                std::int64_t timestamp) {
    if (!validProfile(profile)) return std::unexpected("trans_emp31: invalid client profile");
    auto keypair = crypto::Secp192K1::generate();
    if (!keypair) {
        return std::unexpected("trans_emp31: " + keypair.error());
    }
    auto share = crypto::Secp192K1::sharedKey(keypair->privateKey, resolveServerPub(profile));
    if (!share) {
        return std::unexpected("trans_emp31: " + share.error());
    }

    std::array<std::uint8_t, 16> randomKey{};
    if (RAND_bytes(randomKey.data(), static_cast<int>(randomKey.size())) != 1) {
        return std::unexpected("trans_emp31: RAND_bytes failed");
    }

    const auto tlvs = buildQrTlvs(profile, guid);

    Writer body;
    body.u16(0);
    body.i32(profile.appId);
    body.i64(0);
    body.u8(0);
    body.u16(0);
    body.raw(tlvs);

    Writer content;
    content.u16(0x31);
    for (int i = 0; i < 21; ++i) {
        content.u8(0);
    }
    content.u8(0x03);
    content.u16(0);
    content.u16(0x32);
    content.u32(0);
    content.i64(0);
    content.raw(body.data());
    content.u8(0x03);

    const auto ts = timestamp > 0
                        ? static_cast<std::uint32_t>(timestamp & 0xFFFFFFFF)
                        : static_cast<std::uint32_t>(std::time(nullptr) & 0xFFFFFFFF);
    Writer inner;
    inner.u32(ts);
    inner.u8(0x02);
    inner.u16(static_cast<std::uint16_t>(content.size() + 3));
    inner.raw(content.data());

    Writer wrapper;
    wrapper.u8(0);
    wrapper.u16(static_cast<std::uint16_t>(inner.size()));
    wrapper.i32(profile.appId);
    wrapper.u32(0x72);
    wrapper.u16(0);
    wrapper.u8(0);
    wrapper.raw(inner.data());

    Writer encHead;
    encHead.u8(0x01);
    encHead.u8(0x01);
    encHead.raw(randomKey);
    encHead.u16(0x102);
    encHead.u16(static_cast<std::uint16_t>(keypair->publicKeyCompressed.size()));
    encHead.raw(keypair->publicKeyCompressed);

    const auto teaBody = crypto::teaEncrypt(wrapper.data(), *share);

    Writer payload;
    writeWtLoginPrefix(payload, 0x812, 0, profile);
    payload.raw(encHead.data());
    payload.raw(teaBody);
    payload.u8(0x03);

    Writer packet;
    packet.u8(0x02);
    packet.u16(static_cast<std::uint16_t>(payload.size() + 3));
    packet.raw(payload.data());

    TransEmp31Request out;
    out.packet = packet.take();
    out.shareKey = *share;
    out.clientPrivate = keypair->privateKey;
    out.randomKey = randomKey;
    return out;
}

std::expected<std::vector<std::uint8_t>, std::string>
buildTransEmp12(const platform::ClientProfile& profile,
                const TransEmp31Request& attempt,
                std::span<const std::uint8_t> qrSessionSig,
                std::int64_t timestamp) {
    if (!validProfile(profile)) return std::unexpected("trans_emp12: invalid client profile");
    if (qrSessionSig.empty() || qrSessionSig.size() > 1024) {
        return std::unexpected("trans_emp12: invalid QR session signature length");
    }
    // Layout validated against the reference's live, unscanned poll behavior.
    Writer content;
    content.u16(0x12);
    for (int i = 0; i < 21; ++i) content.u8(0);
    content.u8(0x03);
    content.u16(0);
    content.u16(0x32);
    content.u32(0);
    content.i64(0);
    content.u16(0);
    content.i32(profile.appId);
    content.u16(static_cast<std::uint16_t>(qrSessionSig.size()));
    content.raw(qrSessionSig);
    for (int i = 0; i < 13; ++i) content.u8(0);
    content.u8(0x03);
    SensitiveVector contentSecret{content.take()};

    const auto ts = timestamp > 0
                        ? static_cast<std::uint32_t>(timestamp & 0xFFFFFFFF)
                        : static_cast<std::uint32_t>(std::time(nullptr) & 0xFFFFFFFF);
    Writer inner;
    inner.u32(ts);
    inner.u8(0x02);
    inner.u16(static_cast<std::uint16_t>(contentSecret.bytes.size() + 3));
    inner.raw(contentSecret.bytes);
    SensitiveVector innerSecret{inner.take()};

    Writer wrapper;
    wrapper.u8(0);
    wrapper.u16(static_cast<std::uint16_t>(innerSecret.bytes.size()));
    wrapper.i32(profile.appId);
    wrapper.u32(0x72);
    wrapper.u16(0);
    wrapper.u8(0);
    wrapper.raw(innerSecret.bytes);

    SensitiveVector plain{wrapper.take()};
    return wrapWtLogin(profile, attempt, 0x812, 0, plain.bytes);
}

} // namespace deepsuki::qqnt::wtlogin
