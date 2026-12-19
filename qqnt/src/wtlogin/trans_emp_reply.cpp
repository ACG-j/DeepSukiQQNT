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
#include "deepsuki/qqnt/crypto/tea.hpp"
#include "deepsuki/qqnt/platform/profile.hpp"
#include "sensitive_vector.hpp"

#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"
#include "deepsuki/qqnt/wtlogin/trans_emp.hpp"

namespace deepsuki::qqnt::wtlogin {
namespace {

using codec::ProtoReader;
using codec::Reader;
using detail::SensitiveVector;

std::expected<QrResult, std::string> parseCode2d(std::span<const std::uint8_t> inner) {
    if (inner.size() < 5) {
        return std::unexpected("code2d: frame too short");
    }
    const std::uint8_t encFlag = inner[1];
    const std::uint16_t layer = codec::loadBe16(inner.data() + 2);
    if (layer == 0 || static_cast<std::size_t>(layer) + 5 > inner.size()) {
        return std::unexpected("code2d: bad layer length");
    }
    if (encFlag != 0) {
        return std::unexpected("code2d: encrypted layer requires StKey");
    }
    auto body = inner.subspan(5, layer);
    if (body.size() < 32) {
        return std::unexpected("code2d: body too short");
    }
    if (body[0] != 2 || codec::loadBe16(body.data() + 1) != body.size()) {
        return std::unexpected("code2d: invalid body header");
    }
    const std::uint16_t command = codec::loadBe16(body.data() + 3);

    for (const std::size_t headerSize :
         {static_cast<std::size_t>(43), static_cast<std::size_t>(39)}) {
        if (body.size() < headerSize + 9) {
            continue;
        }
        Reader tr(body.subspan(headerSize));
        std::uint16_t dummyRaw = 0;
        std::int32_t appId = 0;
        std::uint8_t retcode = 0;
        std::uint16_t sigLen = 0;
        std::span<const std::uint8_t> sigView;
        if (!tr.u16(dummyRaw) || !tr.i32(appId) || !tr.u8(retcode) ||
            !tr.u16(sigLen) || !tr.raw(sigLen, sigView)) {
            continue;
        }
        if (dummyRaw != 0 || appId <= 0) continue;
        const auto entries = codec::parseTlvList(tr.tail());
        if (!entries) continue;

        QrResult result;
        result.command = command;
        result.dummy = static_cast<std::int16_t>(dummyRaw);
        result.appId = appId;
        result.retcode = retcode;
        result.sig.assign(sigView.begin(), sigView.end());

        for (const auto& entry : entries->entries) {
            result.tlvs.push_back(
                TlvEntry{entry.tag, std::vector<std::uint8_t>(entry.value.begin(), entry.value.end())});
        }
        for (const auto& entry : result.tlvs) {
            if (entry.tag != 0xD1) {
                continue;
            }
            ProtoReader pr(entry.value);
            std::uint32_t field = 0;
            std::uint32_t wireType = 0;
            while (pr.nextField(field, wireType)) {
                if ((field == 2 || field == 3) && wireType == 2) {
                    std::span<const std::uint8_t> value;
                    if (!pr.readBytes(value)) {
                        break;
                    }
                    if (field == 2) {
                        result.qrUrl.assign(reinterpret_cast<const char*>(value.data()),
                                            value.size());
                    } else {
                        result.qrSig.assign(reinterpret_cast<const char*>(value.data()),
                                            value.size());
                    }
                } else if (!pr.skipField(wireType)) {
                    break;
                }
            }
        }
        return result;
    }
    return std::unexpected("code2d: no valid TLV block found");
}

} // namespace

QrPollResult::Confirmation::~Confirmation() { clear(); }

QrPollResult::Confirmation::Confirmation(Confirmation&& other) noexcept
    : uin(std::exchange(other.uin, 0)), tlv1e(std::move(other.tlv1e)),
      tlv19(std::move(other.tlv19)), tlv18(std::move(other.tlv18)) {
    other.clear();
}

QrPollResult::Confirmation& QrPollResult::Confirmation::operator=(Confirmation&& other) noexcept {
    if (this != &other) {
        clear();
        uin = std::exchange(other.uin, 0);
        tlv1e = std::move(other.tlv1e);
        tlv19 = std::move(other.tlv19);
        tlv18 = std::move(other.tlv18);
        other.clear();
    }
    return *this;
}

void QrPollResult::Confirmation::clear() noexcept {
    for (auto* value : {&tlv1e, &tlv19, &tlv18}) {
        if (!value->empty()) OPENSSL_cleanse(value->data(), value->size());
        value->clear();
    }
    uin = 0;
}

std::expected<std::vector<std::uint8_t>, std::string>
decryptTransEmpCode2d(std::span<const std::uint8_t> wtloginPacket,
                      std::span<const std::uint8_t, 24> clientPrivate,
                      std::span<const std::uint8_t> serverPublicKey) {
    Reader r(wtloginPacket);
    std::uint8_t headFlag = 0;
    std::uint16_t bodyLen = 0;
    std::uint16_t version = 0;
    std::uint16_t reportCommand = 0;
    std::uint16_t sequence = 0;
    std::uint32_t uin = 0;
    std::uint8_t flag = 0;
    std::uint8_t encType = 0;
    std::uint8_t state = 0;
    if (!r.u8(headFlag) || !r.u16(bodyLen) || !r.u16(version) || !r.u16(reportCommand) ||
        !r.u16(sequence) || !r.u32(uin) || !r.u8(flag) || !r.u8(encType) || !r.u8(state)) {
        return std::unexpected("wtlogin reply: truncated header");
    }
    if (headFlag != 0x02) {
        return std::unexpected("wtlogin reply: unexpected header flag");
    }
    auto rest = r.tail();
    if (rest.size() < 2) {
        return std::unexpected("wtlogin reply: missing trailer");
    }
    auto cipher = rest.first(rest.size() - 1); // drop 0x03 trailer
    if (encType != 0 && encType != 4) {
        return std::unexpected("wtlogin reply: unsupported encrypt type " +
                               std::to_string(encType));
    }
    if (encType == 0 && state != 0) {
        return std::unexpected("wtlogin reply: unsupported encrypt state " +
                               std::to_string(state));
    }

    auto shareKey = crypto::Secp192K1::sharedKey(
        clientPrivate,
        serverPublicKey.empty() ? std::span<const std::uint8_t>(crypto::kQQWtLoginServerPub)
                                : serverPublicKey);
    if (!shareKey) {
        return std::unexpected("wtlogin reply: " + shareKey.error());
    }
    auto layer1 = crypto::teaDecrypt(cipher, *shareKey);
    if (layer1.empty()) {
        return std::unexpected("wtlogin reply: first TEA layer failed");
    }
    if (encType == 0) {
        return layer1;
    }
    if (layer1.size() < 3) {
        return std::unexpected("wtlogin reply: first TEA layer failed");
    }
    Reader l1(layer1);
    std::uint16_t ephemLen = 0;
    std::span<const std::uint8_t> ephem;
    if (!l1.u16(ephemLen) || !l1.raw(ephemLen, ephem) || ephem.empty() ||
        (ephemLen != 25 && ephemLen != 49)) {
        return std::unexpected("wtlogin reply: bad ephemeral public key");
    }
    auto layer2Key = crypto::Secp192K1::sharedKey(clientPrivate, ephem);
    if (!layer2Key) {
        return std::unexpected("wtlogin reply: " + layer2Key.error());
    }
    auto layer2 = crypto::teaDecrypt(l1.tail(), *layer2Key);
    if (layer2.empty()) {
        return std::unexpected("wtlogin reply: second TEA layer failed");
    }
    return layer2;
}

std::expected<QrResult, std::string>
parseTransEmpReply(std::span<const std::uint8_t> wtloginPacket,
                   std::span<const std::uint8_t, 24> clientPrivate,
                   std::span<const std::uint8_t> serverPublicKey) {
    auto code2d = decryptTransEmpCode2d(wtloginPacket, clientPrivate, serverPublicKey);
    if (!code2d) return std::unexpected(code2d.error());
    SensitiveVector plain{std::move(*code2d)};
    return parseCode2d(plain.bytes);
}

std::expected<QrPollResult, std::string>
parseTransEmp12Code2d(std::span<const std::uint8_t> code2d, std::int32_t expectedAppId) {
    if (expectedAppId <= 0 || code2d.size() < 10 || code2d[1] != 0) {
        return std::unexpected("trans_emp12: invalid code2d wrapper");
    }
    const auto length = codec::loadBe16(code2d.data() + 2);
    if (length < 5 || static_cast<std::size_t>(length) + 5 > code2d.size()) {
        return std::unexpected("trans_emp12: invalid code2d length");
    }
    const auto body = code2d.subspan(5, length);
    if (body[0] != 2 || codec::loadBe16(body.data() + 1) != body.size()) {
        return std::unexpected("trans_emp12: invalid code2d body header");
    }
    if (codec::loadBe16(body.data() + 3) != 0x12) {
        return std::unexpected("trans_emp12: unexpected code2d command");
    }
    for (const std::size_t headerSize : {std::size_t{43}, std::size_t{39}}) {
        if (body.size() < headerSize + 7) continue;
        Reader reader(body.subspan(headerSize));
        std::uint16_t reserved = 0;
        std::int32_t appId = 0;
        std::uint8_t status = 0;
        if (!reader.u16(reserved) || !reader.i32(appId) || !reader.u8(status) ||
            reserved != 0 || appId != expectedAppId) continue;

        QrPollResult result;
        switch (status) {
            case 0x00: {
                Reader confirmed(reader.tail());
                std::span<const std::uint8_t> uinBytes;
                std::span<const std::uint8_t> reservedBytes;
                if (!confirmed.raw(8, uinBytes) || !confirmed.raw(4, reservedBytes)) {
                    return std::unexpected("trans_emp12: malformed confirmation");
                }
                const auto entries = codec::parseTlvList(confirmed.tail());
                if (!entries) return std::unexpected("trans_emp12: malformed confirmation TLV");
                QrPollResult::Confirmation data;
                data.uin = codec::loadBe64(uinBytes.data());
                for (const auto& entry : entries->entries) {
                    std::vector<std::uint8_t>* destination = nullptr;
                    if (entry.tag == 0x1e) destination = &data.tlv1e;
                    else if (entry.tag == 0x19) destination = &data.tlv19;
                    else if (entry.tag == 0x18) destination = &data.tlv18;
                    if (destination) {
                        if (!destination->empty() || entry.value.empty()) {
                            return std::unexpected("trans_emp12: invalid confirmation TLV");
                        }
                        destination->assign(entry.value.begin(), entry.value.end());
                    }
                }
                if (data.tlv1e.empty() || data.tlv19.empty() || data.tlv18.empty()) {
                    return std::unexpected("trans_emp12: missing confirmation TLV");
                }
                result.state = QrPollState::Confirmed;
                result.confirmation = std::move(data);
                break;
            }
            case 0x11: result.state = QrPollState::Expired; break;
            case 0x30: result.state = QrPollState::WaitingForScan; break;
            case 0x35: result.state = QrPollState::WaitingForConfirmation; break;
            case 0x36: result.state = QrPollState::Cancelled; break;
            case 0x90: result.state = QrPollState::Invalid; break;
            default: return std::unexpected("trans_emp12: unsupported status");
        }
        return result;
    }
    return std::unexpected("trans_emp12: invalid app ID or response header");
}

} // namespace deepsuki::qqnt::wtlogin
