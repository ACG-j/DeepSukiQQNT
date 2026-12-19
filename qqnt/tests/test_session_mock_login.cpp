#include "session_mock_login.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "deepsuki/qqnt/codec/tlv.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"
#include "deepsuki/qqnt/crypto/tea.hpp"

using namespace deepsuki::qqnt;

namespace session_lifecycle_test {

MockLogin::MockLogin() {
    auto kp = crypto::Secp192K1::generate();
    if (!kp) throw std::runtime_error("mock login: server keys unavailable");
    serverKeys_ = *kp;
}

std::vector<std::uint8_t> MockLogin::transEmpReply(
    std::span<const std::uint8_t> wtPacket, std::uint64_t uin) {
    // client public key is at [50..75), cipher at [75..size-1)
    if (wtPacket.size() <= 76) throw std::runtime_error("mock login: short request");
    auto clientPub = wtPacket.subspan(50, 25);
    auto share = crypto::Secp192K1::sharedKey(serverKeys_.privateKey, clientPub);
    if (!share) throw std::runtime_error("mock login: missing shared key");
    auto cipher = wtPacket.subspan(75, wtPacket.size() - 76);
    auto plain = crypto::teaDecrypt(cipher, *share);
    if (plain.size() <= 23) throw std::runtime_error("mock login: short login payload");
    const std::int32_t reqAppId = static_cast<std::int32_t>(codec::loadBe32(plain.data() + 3));
    const std::uint16_t subCmd = codec::loadBe16(plain.data() + 21);

    auto wrapCode2dReply = [&](std::span<const std::uint8_t> body) {
        codec::Writer wrapper;
        wrapper.u8(0);
        wrapper.u8(0);
        wrapper.u16(static_cast<std::uint16_t>(body.size()));
        wrapper.u8(0);
        wrapper.raw(body);

        auto ephem = crypto::Secp192K1::generate();
        if (!ephem) throw std::runtime_error("mock login: ephemeral keys unavailable");
        auto layer2Key = crypto::Secp192K1::sharedKey(ephem->privateKey, clientPub);
        if (!layer2Key) throw std::runtime_error("mock login: missing reply key");
        auto l2 = crypto::teaEncrypt(wrapper.data(), *layer2Key);

        codec::Writer l1Plain;
        l1Plain.u16(static_cast<std::uint16_t>(ephem->publicKeyCompressed.size()));
        l1Plain.raw(ephem->publicKeyCompressed);
        l1Plain.raw(l2);
        auto l1 = crypto::teaEncrypt(l1Plain.data(), *share);

        codec::Writer pkt;
        pkt.u8(2);
        pkt.u16(static_cast<std::uint16_t>(17 + l1.size()));
        pkt.u16(8001);
        pkt.u16(0x812);
        pkt.u16(0);
        pkt.u32(0);
        pkt.u8(0);
        pkt.u8(4); // ECDH 2-layer
        pkt.u8(0);
        pkt.raw(l1);
        pkt.u8(3);
        return pkt.take();
    };

    if (subCmd == 0x31) {
        codec::ProtoWriter qrExt;
        qrExt.stringField(2, "https://qr.example.invalid/?k=synthetic");
        qrExt.stringField(3, "synthetic");
        const std::array<std::uint8_t, 4> fakePng{0x89, 0x50, 0x4E, 0x47};
        const std::array<codec::TlvView, 2> tlvs{{{0x17, fakePng}, {0xD1, qrExt.data()}}};
        auto encodedTlvs = codec::encodeTlvList(tlvs);
        if (!encodedTlvs) throw std::runtime_error("mock login: cannot encode QR fields");

        codec::Writer body;
        body.u8(2);
        body.u16(0);
        body.u16(0x31);
        while (body.size() < 43) body.u8(0);
        body.u16(0);
        body.i32(reqAppId);
        body.u8(0);
        const std::array<std::uint8_t, 4> sig{9, 8, 7, 6};
        body.u16(static_cast<std::uint16_t>(sig.size()));
        body.raw(sig);
        body.raw(*encodedTlvs);
        body.u8(3);
        auto bodyBytes = body.take();
        bodyBytes[1] = static_cast<std::uint8_t>(bodyBytes.size() >> 8);
        bodyBytes[2] = static_cast<std::uint8_t>(bodyBytes.size());

        return wrapCode2dReply(bodyBytes);
    } else if (subCmd == 0x12) {
        const int n = ++pollCount_;
        const bool dropConfirmation = dropConfirmationPoll_.load(std::memory_order_relaxed);
        if (dropConfirmation && n == 3) return {};
        std::uint8_t status = 0x30;
        if (n == 2) status = 0x35;
        else if (n >= (dropConfirmation ? 4 : 3)) status = 0x00;

        codec::Writer body;
        body.u8(2);
        body.u16(0);
        body.u16(0x12);
        while (body.size() < 43) body.u8(0);
        body.u16(0);
        body.i32(reqAppId);
        body.u8(status);
        if (status == 0x00) {
            body.i64(uin);
            body.u32(0);
            const std::array<codec::TlvView, 3> tlvs{{
                {0x1e, tgtgtKey_}, {0x19, noPicSig_}, {0x18, tempA1_}}};
            auto enc = codec::encodeTlvList(tlvs);
            if (!enc) throw std::runtime_error("mock login: cannot encode confirmation fields");
            body.raw(*enc);
        }
        body.u8(3);
        auto bodyBytes = body.take();
        bodyBytes[1] = static_cast<std::uint8_t>(bodyBytes.size() >> 8);
        bodyBytes[2] = static_cast<std::uint8_t>(bodyBytes.size());

        return wrapCode2dReply(bodyBytes);
    }
    return {};
}

std::vector<std::uint8_t> MockLogin::login09Reply(std::span<const std::uint8_t> wtPacket) const {
    if (wtPacket.size() <= 76) throw std::runtime_error("mock login: short request");
    auto clientPub = wtPacket.subspan(50, 25);
    auto share = crypto::Secp192K1::sharedKey(serverKeys_.privateKey, clientPub);
    if (!share) throw std::runtime_error("mock login: missing shared key");

    codec::ProtoWriter t543;
    t543.nestedField(9, [](codec::ProtoWriter& common) {
        common.nestedField(11, [](codec::ProtoWriter& rspNt) {
            rspNt.stringFieldAlways(1, "u_synthetic_10001");
        }, true);
    }, true);

    codec::Writer t11a;
    t11a.u16(1);
    t11a.u8(20);
    t11a.u8(1);
    const std::string nick = "SukiTest";
    t11a.u8(static_cast<std::uint8_t>(nick.size()));
    t11a.raw(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(nick.data()), nick.size()));

    const std::array<std::uint8_t, 4> a2{0xA2, 1, 2, 3};
    const std::array<std::uint8_t, 4> d2{0xD2, 4, 5, 6};
    const std::array<codec::TlvView, 5> inner{{
        {0x10a, a2},
        {0x143, d2},
        {0x305, issuedD2Key_},
        {0x11a, t11a.data()},
        {0x543, t543.data()},
    }};
    auto innerBytes = codec::encodeTlvList(inner);
    if (!innerBytes) throw std::runtime_error("mock login: cannot encode inner fields");
    auto t119 = crypto::teaEncrypt(*innerBytes, tgtgtKey_);
    const std::array<codec::TlvView, 1> outer{{{0x119, t119}}};
    auto outerBytes = codec::encodeTlvList(outer);
    if (!outerBytes) throw std::runtime_error("mock login: cannot encode outer fields");

    codec::Writer plain;
    plain.u16(9);
    plain.u8(0);
    plain.raw(*outerBytes);
    auto cipher = crypto::teaEncrypt(plain.data(), *share);

    codec::Writer pkt;
    pkt.u8(2);
    pkt.u16(static_cast<std::uint16_t>(17 + cipher.size()));
    pkt.u16(8001);
    pkt.u16(0x810);
    pkt.u16(0);
    pkt.u32(10001);
    pkt.u8(0);
    pkt.u8(0);
    pkt.u8(0);
    pkt.raw(cipher);
    pkt.u8(3);
    return pkt.take();
}

} // namespace session_lifecycle_test
