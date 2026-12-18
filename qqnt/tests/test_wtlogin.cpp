#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <span>
#include <string>

#include "deepsuki/qqnt/codec/service_frame.hpp"
#include "deepsuki/qqnt/codec/sso.hpp"
#include "deepsuki/qqnt/crypto/secp192k1.hpp"
#include "deepsuki/qqnt/crypto/tea.hpp"
#include "deepsuki/qqnt/platform/profile.hpp"
#include "test_vectors.hpp"
#include "wtlogin_hex_fixture.hpp"

#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "deepsuki/qqnt/codec/tlv.hpp"
#include "deepsuki/qqnt/wtlogin/trans_emp.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"

using namespace deepsuki::qqnt;
using wtlogin_fixture::fixedFromHex;
using wtlogin_fixture::fromHex;
using wtlogin_fixture::safeFromHex;

TEST_CASE("trans_emp 0x31 reply decodes to the QR URL", "[wtlogin][vector]") {
    const auto frameBytes = fromHex(testdata::kReplyFrame);
    auto svc = codec::parseServiceFrame(frameBytes);
    REQUIRE(svc.has_value());
    REQUIRE(svc->protocol == codec::ServiceProtocol::Protocol12);
    REQUIRE(svc->encrypt == codec::EncryptType::Empty);
    REQUIRE(svc->layout == "request12-nod2");

    auto plain = codec::decryptServicePayload(*svc, crypto::kZeroTeaKey);
    REQUIRE(plain.has_value());

    auto sso = codec::parseSsoResponse(*plain);
    REQUIRE(sso.has_value());
    REQUIRE(sso->sequence == testdata::kReplySeq);
    const bool expectedCommand = sso->command == "wtlogin.trans_emp";
    REQUIRE(expectedCommand);
    REQUIRE(sso->dataFlag == 0);

    const auto clientPrivate = fixedFromHex<24>(testdata::kReplyClientPriv);
    auto qr = wtlogin::parseTransEmpReply(sso->payload, clientPrivate);
    REQUIRE(qr.has_value());
    REQUIRE(qr->command == 0x31);
    REQUIRE(qr->appId == 1600001604);
    REQUIRE(qr->retcode == 0);
    REQUIRE(qr->sig.size() == 24);
    REQUIRE(qr->tlvs.size() == 3);
    REQUIRE(qr->qrUrl == std::string(testdata::kReplyUrl));
    REQUIRE(qr->qrSig == std::string(testdata::kReplyQrSig));
}

TEST_CASE("trans_emp 0x31 builder produces a well-formed wtlogin packet",
          "[wtlogin][build]") {
    platform::ClientProfile profile;
    const auto guid = fixedFromHex<16>("00112233445566778899aabbccddeeff");

    auto req = wtlogin::buildTransEmp31(profile, guid, 1700000000);
    REQUIRE(req.has_value());
    const auto& packet = req->packet;

    REQUIRE(packet.size() > 32);
    REQUIRE(packet.front() == 0x02);
    REQUIRE(codec::loadBe16(packet.data() + 1) == packet.size());
    REQUIRE(codec::loadBe16(packet.data() + 3) == 8001);
    REQUIRE(codec::loadBe16(packet.data() + 5) == 0x0812);
    REQUIRE(packet.back() == 0x03);

    const auto expectedShare =
        crypto::Secp192K1::sharedKey(req->clientPrivate, crypto::kQQWtLoginServerPub);
    REQUIRE(expectedShare.has_value());
    REQUIRE(*expectedShare == req->shareKey);
    REQUIRE(packet.at(13) == 0x03);
    REQUIRE(packet.at(14) == 0x87);
    REQUIRE(packet.at(15) == 0x00);
    REQUIRE(codec::loadBe32(packet.data() + 16) == profile.ntSsoVersion);
    REQUIRE(codec::loadBe32(packet.data() + 20) == 13172U);
    REQUIRE(codec::loadBe32(packet.data() + 24) == 0U);

    std::size_t pos = 28;
    REQUIRE(packet.at(pos) == 0x01);
    REQUIRE(packet.at(pos + 1) == 0x01);
    REQUIRE(std::equal(req->randomKey.begin(), req->randomKey.end(),
                       packet.begin() + static_cast<std::ptrdiff_t>(pos + 2)));
    REQUIRE(codec::loadBe16(packet.data() + pos + 18) == 0x0102);
    REQUIRE(codec::loadBe16(packet.data() + pos + 20) == 25);

    auto expectedPub = crypto::Secp192K1::packCompressedPublic(req->clientPrivate);
    REQUIRE(expectedPub.has_value());
    REQUIRE(std::equal(expectedPub->begin(), expectedPub->end(),
                       packet.begin() + static_cast<std::ptrdiff_t>(pos + 22)));

    const std::size_t cipherOffset = pos + 22 + 25;
    REQUIRE(cipherOffset < packet.size());
    const std::span<const std::uint8_t> cipher(packet.data() + cipherOffset,
                                              packet.size() - 1 - cipherOffset);
    const auto wrapper = crypto::teaDecrypt(cipher, req->shareKey);
    REQUIRE(!wrapper.empty());

    codec::Reader wr(wrapper);
    std::uint8_t zero = 1;
    std::uint16_t innerLen = 0;
    std::int32_t appId = 0;
    std::uint32_t marker = 0;
    std::uint16_t reserved = 1;
    std::uint8_t reservedFlag = 1;
    REQUIRE(wr.u8(zero));
    REQUIRE(zero == 0);
    REQUIRE(wr.u16(innerLen));
    REQUIRE(innerLen > 0);
    REQUIRE(wr.i32(appId));
    REQUIRE(appId == profile.appId);
    REQUIRE(wr.u32(marker));
    REQUIRE(marker == 0x72);
    REQUIRE(wr.u16(reserved));
    REQUIRE(reserved == 0);
    REQUIRE(wr.u8(reservedFlag));
    REQUIRE(reservedFlag == 0);

    codec::Reader ir(wr.tail());
    std::uint32_t timestamp = 0;
    std::uint8_t innerFlag = 0;
    REQUIRE(ir.u32(timestamp));
    REQUIRE(timestamp == 1700000000);
    REQUIRE(ir.u8(innerFlag));
    REQUIRE(innerFlag == 0x02);

    std::uint16_t contentLen = 0;
    REQUIRE(ir.u16(contentLen));
    REQUIRE(contentLen > 3);
    std::uint16_t contentCommand = 0;
    REQUIRE(ir.u16(contentCommand));
    REQUIRE(contentCommand == 0x31);

    // Inspect QR TLV 0x1D, 0x35, and 0x66 field widths (u32, not u16) and profile mapping.
    REQUIRE(ir.tail().size() > 39);
    codec::Reader qrReader(ir.tail().subspan(38));
    std::uint16_t zeroHead = 1;
    std::int32_t qrAppId = 0;
    std::span<const std::uint8_t> qrUinRaw;
    std::uint8_t qrFlag = 1;
    std::uint16_t qrSubEmpty = 1;
    REQUIRE(qrReader.u16(zeroHead));
    REQUIRE(zeroHead == 0);
    REQUIRE(qrReader.i32(qrAppId));
    REQUIRE(qrAppId == profile.appId);
    REQUIRE(qrReader.raw(8, qrUinRaw));
    REQUIRE(codec::loadBe64(qrUinRaw.data()) == 0);
    REQUIRE(qrReader.u8(qrFlag));
    REQUIRE(qrReader.u16(qrSubEmpty));
    REQUIRE(qrReader.remaining() > 1);
    const auto qrTlvs = codec::parseTlvList(qrReader.tail().first(qrReader.remaining() - 1));
    REQUIRE(qrTlvs.has_value());
    auto findTlv = [&](std::uint16_t tag) -> std::optional<std::span<const std::uint8_t>> {
        for (const auto& e : qrTlvs->entries) {
            if (e.tag == tag) return e.value;
        }
        return std::nullopt;
    };
    const auto t1d = findTlv(0x1D);
    const auto t1b = findTlv(0x1B);
    const auto td1 = findTlv(0xD1);
    const auto t35 = findTlv(0x35);
    const auto t66 = findTlv(0x66);
    REQUIRE(t1d.has_value());
    REQUIRE(t1b.has_value());
    REQUIRE(t1b->size() == 30);
    const std::array<std::uint32_t, 7> expectedQrDimensions{0, 0, 3, 4, 72, 2, 2};
    for (std::size_t i = 0; i < expectedQrDimensions.size(); ++i) {
        REQUIRE(codec::loadBe32(t1b->data() + i * 4) == expectedQrDimensions[i]);
    }
    REQUIRE(codec::loadBe16(t1b->data() + 28) == 0);
    REQUIRE(td1.has_value());
    codec::ProtoReader ext(*td1);
    std::uint32_t extField = 0, extWire = 0;
    std::span<const std::uint8_t> dev;
    REQUIRE(ext.nextField(extField, extWire));
    REQUIRE(extField == 1);
    REQUIRE(ext.readBytes(dev));
    codec::ProtoReader devReader(dev);
    std::string devType, devName;
    REQUIRE(devReader.nextField(extField, extWire));
    REQUIRE(extField == 1);
    REQUIRE(devReader.readString(devType));
    REQUIRE(devType == profile.osName);
    REQUIRE(devReader.nextField(extField, extWire));
    REQUIRE(extField == 2);
    REQUIRE(devReader.readString(devName));
    REQUIRE(devName == profile.deviceName);
    REQUIRE(t35.has_value());
    REQUIRE(t66.has_value());
    REQUIRE(t1d->size() == 10);
    REQUIRE((*t1d)[0] == 0x00);
    REQUIRE(codec::loadBe32(t1d->data() + 1) == profile.miscBitmap);
    REQUIRE(t35->size() == 4);
    REQUIRE(codec::loadBe32(t35->data()) == profile.ntSsoVersion);
    REQUIRE(t66->size() == 4);
    REQUIRE(codec::loadBe32(t66->data()) == profile.ntSsoVersion);

    const auto linuxProf = platform::ClientProfile::linuxLatest();
    auto linuxReq = wtlogin::buildTransEmp31(linuxProf, guid, 1700000000);
    REQUIRE(linuxReq.has_value());
    const auto linuxWrapper = crypto::teaDecrypt(
        std::span<const std::uint8_t>(linuxReq->packet.data() + cipherOffset,
                                      linuxReq->packet.size() - 1 - cipherOffset),
        linuxReq->shareKey);
    REQUIRE(linuxWrapper.size() > 60);
    REQUIRE(codec::loadBe32(linuxWrapper.data() + 3) == static_cast<std::uint32_t>(linuxProf.appId));
    REQUIRE(codec::loadBe32(linuxReq->packet.data() + 16) == linuxProf.ntSsoVersion);
    REQUIRE(codec::loadBe32(linuxReq->packet.data() + 20) == 13172U);
    REQUIRE(linuxProf.miscBitmap == 0x00b7fffcU);
    REQUIRE(platform::ClientProfile::windowsLatest().miscBitmap == 0x00b7fffcU);
}

// Opt-in cross-check: a reference process sends an ephemeral private key, a
// live reply and its independently decoded URL/signature through stdin. The
// comparison reports only success/failure; the values are never logged.
TEST_CASE("live trans_emp reply matches the reference decoder", "[wtlogin][live][.]") {
    std::string privateHex;
    std::string frameHex;
    std::string urlHex;
    std::string sigHex;
    REQUIRE(static_cast<bool>(std::cin >> privateHex >> frameHex >> urlHex >> sigHex));

    const auto privateBytes = safeFromHex(privateHex);
    const auto frame = safeFromHex(frameHex);
    const auto url = safeFromHex(urlHex);
    const auto signature = safeFromHex(sigHex);
    REQUIRE(privateBytes.has_value());
    REQUIRE(privateBytes->size() == 24);
    REQUIRE(frame.has_value());
    REQUIRE(url.has_value());
    REQUIRE(signature.has_value());
    std::array<std::uint8_t, 24> clientPrivate{};
    std::copy(privateBytes->begin(), privateBytes->end(), clientPrivate.begin());

    auto service = codec::parseServiceFrame(*frame);
    REQUIRE(service.has_value());
    auto plain = codec::decryptServicePayload(*service, crypto::kZeroTeaKey);
    REQUIRE(plain.has_value());
    auto sso = codec::parseSsoResponse(*plain);
    REQUIRE(sso.has_value());
    REQUIRE(sso->retcode == 0);
    const bool expectedCommand = sso->command == "wtlogin.trans_emp";
    REQUIRE(expectedCommand);
    auto qr = wtlogin::parseTransEmpReply(sso->payload, clientPrivate);
    REQUIRE(qr.has_value());
    const std::string expectedUrl(url->begin(), url->end());
    const std::string expectedSignature(signature->begin(), signature->end());
    const bool exactMatch = qr->qrUrl == expectedUrl && qr->qrSig == expectedSignature;
    REQUIRE(exactMatch);
}
