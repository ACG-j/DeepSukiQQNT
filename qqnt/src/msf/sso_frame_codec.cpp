module;

module deepsuki.qqnt.msf.sso_frame_codec;
import std;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.crypto.tea;

import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::msf::detail {
namespace {

std::string toHex(std::span<const std::uint8_t> data) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(data.size() * 2);
    for (const std::uint8_t b : data) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

void cleanseVector(std::vector<std::uint8_t>& v) noexcept {
    if (!v.empty()) {
        OPENSSL_cleanse(v.data(), v.size());
        v.clear();
    }
}

} // namespace

SsoFrameCodec::SsoFrameCodec(const std::array<std::uint8_t, 16>& guid)
    : guidHex(toHex(guid)) {}

SsoFrameCodec::~SsoFrameCodec() {
    clearSecrets();
}

void SsoFrameCodec::setIdentity(std::uint64_t uin, std::string newUid) {
    uinString = std::to_string(uin);
    uid = std::move(newUid);
}

void SsoFrameCodec::setDeviceGuid(const std::array<std::uint8_t, 16>& guid) {
    guidHex = toHex(guid);
}

void SsoFrameCodec::setCredentials(std::uint64_t uin, std::string newUid,
                                   std::vector<std::uint8_t> newA2, std::vector<std::uint8_t> newD2,
                                   const std::array<std::uint8_t, 16>& newD2Key) {
    setIdentity(uin, std::move(newUid));
    clearSecrets();
    a2 = std::move(newA2);
    d2 = std::move(newD2);
    d2Key = newD2Key;
    hasCredentials_ = !a2.empty() && !d2.empty();
}

void SsoFrameCodec::clearCredentials() {
    uinString = "0";
    uid.clear();
    clearSecrets();
}

void SsoFrameCodec::clearSecrets() noexcept {
    cleanseVector(a2);
    cleanseVector(d2);
    OPENSSL_cleanse(d2Key.data(), d2Key.size());
    hasCredentials_ = false;
}

std::vector<std::uint8_t> SsoFrameCodec::encode(const SsoRequestOptions& options, std::int32_t seq,
                                                 const codec::SecInfo& secInfo,
                                                 const platform::ClientProfile& profile) const {
    std::vector<std::uint8_t> head;
    if (options.protocol == codec::ServiceProtocol::Protocol12) {
        codec::Sso12Options ssoOpts;
        ssoOpts.sequence = seq;
        ssoOpts.subAppId = profile.subAppId;
        ssoOpts.command = options.command;
        ssoOpts.guidHex = guidHex;
        ssoOpts.version = profile.version;
        ssoOpts.traceParent = codec::makeTraceParent();
        ssoOpts.uid = uid;
        ssoOpts.secInfo = secInfo;
        if (options.encrypt == codec::EncryptType::D2Key) {
            ssoOpts.tgt = a2;
        }
        head = codec::buildSso12Head(ssoOpts);
    } else {
        head = codec::buildSso13Head(options.command, {}, secInfo, guidHex, uid);
    }
    const auto ssoFrame = codec::buildSsoFrame(head, options.payload);
    std::vector<std::uint8_t> outer;
    if (options.encrypt == codec::EncryptType::D2Key) {
        outer = codec::buildServiceFrame(
            options.protocol, options.encrypt, uinString, seq,
            ssoFrame, d2Key,
            options.protocol == codec::ServiceProtocol::Protocol12
                ? std::span<const std::uint8_t>(d2)
                : std::span<const std::uint8_t>{});
    } else {
        outer = codec::buildServiceFrame(
            options.protocol, options.encrypt, uinString, seq, ssoFrame);
    }
    return outer;
}

std::vector<std::uint8_t> SsoFrameCodec::heartbeat(std::int32_t seq) const {
    const std::array<std::uint8_t, 4> body{0x00, 0x00, 0x00, 0x04};
    const auto inner = codec::buildSsoFrame(
        codec::buildSso13Head("Heartbeat.Alive", {}, {}, guidHex, uid), body);
    return codec::buildServiceFrame(codec::ServiceProtocol::Protocol13, codec::EncryptType::None,
                                    uinString, seq, inner);
}

std::optional<codec::SsoResponse> SsoFrameCodec::decode(std::span<const std::uint8_t> frame) const {
    auto svc = codec::parseServiceFrame(frame);
    if (!svc) {
        return std::nullopt;
    }
    std::expected<std::vector<std::uint8_t>, std::string> plain;
    switch (svc->encrypt) {
        case codec::EncryptType::None:
            plain = svc->cipher;
            break;
        case codec::EncryptType::Empty:
            plain = codec::decryptServicePayload(*svc, crypto::kZeroTeaKey);
            break;
        case codec::EncryptType::D2Key:
            if (!hasCredentials_) {
                return std::nullopt;
            }
            plain = codec::decryptServicePayload(*svc, d2Key);
            break;
    }
    if (!plain) {
        return std::nullopt;
    }
    auto sso = codec::parseSsoResponse(*plain);
    if (!plain->empty()) {
        OPENSSL_cleanse(plain->data(), plain->size());
    }
    if (!sso) {
        return std::nullopt;
    }
    return std::move(*sso);
}

} // namespace deepsuki::qqnt::msf::detail
