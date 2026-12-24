module;
#include <cstdint>

module deepsuki.qqnt.wtlogin.nt_login;
import std;
import mcpplibs.mwrap.openssl;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.codec.wire;
using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::wtlogin {
namespace {

using codec::ProtoReader;
using codec::ProtoWriter;
using codec::Writer;

constexpr std::array<uint8_t, 32> kDefaultVerifyHashKey = {
    0xe2, 0x73, 0x3b, 0xf4, 0x03, 0x14, 0x99, 0x13, 0xcb, 0xf8, 0x0c, 0x7a, 0x95, 0x16, 0x8b, 0xd4,
    0xca, 0x69, 0x35, 0xee, 0x53, 0xcd, 0x39, 0x76, 0x4b, 0xee, 0xbe, 0x2e, 0x00, 0x7e, 0x3a, 0xee,
};

constexpr std::array<uint8_t, 65> kDefaultNtServerPublicKey = {
    0x04,
    0x9D, 0x14, 0x23, 0x33, 0x27, 0x35, 0x98, 0x0E, 0xDA, 0xBE, 0x7E, 0x9E, 0xA4, 0x51, 0xB3, 0x39,
    0x5B, 0x6F, 0x35, 0x25, 0x0D, 0xB8, 0xFC, 0x56, 0xF2, 0x58, 0x89, 0xF6, 0x28, 0xCB, 0xAE, 0x3E,
    0x8E, 0x73, 0x07, 0x79, 0x14, 0x07, 0x1E, 0xEE, 0xBC, 0x10, 0x8F, 0x4E, 0x01, 0x70, 0x05, 0x77,
    0x92, 0xBB, 0x17, 0xAA, 0x30, 0x3A, 0xF6, 0x52, 0x31, 0x3D, 0x17, 0xC1, 0xAC, 0x81, 0x5E, 0x79,
};

template <typename Fn>
void parseProtoLoop(std::span<const uint8_t> data, Fn&& handler) {
    ProtoReader reader(data);
    uint32_t field = 0;
    uint32_t wt = 0;
    while (!reader.done() && reader.nextField(field, wt)) {
        handler(reader, field, wt);
    }
}

uint32_t platformEnumForProfile(const platform::ClientProfile& profile) noexcept {
    if (profile.vendorOs == "win32") return 4;
    if (profile.vendorOs == "darwin") return 5;
    if (profile.vendorOs == "linux") return 7;
    if (profile.osName == "Windows") return 4;
    if (profile.osName == "Mac") return 5;
    if (profile.osName == "Linux") return 7;
    return 4;
}

}  // namespace

std::expected<std::vector<uint8_t>, std::string> aesGcmEncrypt(
    std::span<const uint8_t> plaintext,
    std::span<const uint8_t> key);
std::expected<std::vector<uint8_t>, std::string> aesGcmDecrypt(
    std::span<const uint8_t> encrypted,
    std::span<const uint8_t> key);

std::expected<std::vector<uint8_t>, std::string> buildSsoKeyExchangeRequest(
    uint64_t uin,
    std::span<const uint8_t, 16> guid,
    const P256KeyPair& clientKeys,
    uint32_t timestamp,
    std::span<const uint8_t> serverPublicKey) {
    if (timestamp == 0) {
        timestamp = static_cast<uint32_t>(std::time(nullptr));
    }
    const std::span<const uint8_t> srvPub =
        serverPublicKey.empty()
            ? std::span<const uint8_t>(kDefaultNtServerPublicKey)
            : serverPublicKey;

    auto shareKey = deriveP256SharedSecret(clientKeys, srvPub);
    if (!shareKey.has_value()) {
        return std::unexpected(shareKey.error());
    }

    ProtoWriter secretBuf;
    secretBuf.stringField(1, std::to_string(uin));
    secretBuf.bytesField(2, guid);

    auto encSecret = aesGcmEncrypt(secretBuf.data(), *shareKey);
    if (!encSecret.has_value()) {
        return std::unexpected(encSecret.error());
    }

    Writer verifyPkt;
    verifyPkt.raw(clientKeys.publicUncompressed);
    verifyPkt.i32(1);
    verifyPkt.raw(*encSecret);
    verifyPkt.i32(0);
    verifyPkt.u32(timestamp);

    std::array<uint8_t, SHA256_DIGEST_LENGTH> sha{};
    SHA256(verifyPkt.data().data(), verifyPkt.data().size(), sha.data());

    auto verifyHash = aesGcmEncrypt(sha, kDefaultVerifyHashKey);
    if (!verifyHash.has_value()) {
        return std::unexpected(verifyHash.error());
    }

    ProtoWriter req;
    req.bytesField(1, clientKeys.publicUncompressed);
    req.varintField(2, 1);
    req.bytesField(3, *encSecret);
    req.varintField(4, timestamp);
    req.bytesField(5, *verifyHash);
    return req.take();
}

std::expected<KeyExchangeSession, std::string> parseSsoKeyExchangeResponse(
    std::span<const uint8_t> responsePayload,
    const P256KeyPair& clientKeys) {
    if (responsePayload.empty()) {
        return std::unexpected("Empty SsoKeyExchange response");
    }
    std::vector<uint8_t> encSecret;
    std::vector<uint8_t> serverPub;
    parseProtoLoop(responsePayload, [&](ProtoReader& r, uint32_t f, uint32_t wt) {
        if (f == 1 && wt == 2) {
            (void)r.readBytesVec(encSecret);
        } else if (f == 3 && wt == 2) {
            (void)r.readBytesVec(serverPub);
        } else {
            (void)r.skipField(wt);
        }
    });

    auto shareKey = deriveP256SharedSecret(clientKeys, serverPub);
    if (!shareKey.has_value()) {
        return std::unexpected(shareKey.error());
    }
    auto plainSecret = aesGcmDecrypt(encSecret, *shareKey);
    if (!plainSecret.has_value()) {
        return std::unexpected(plainSecret.error());
    }

    KeyExchangeSession session;
    parseProtoLoop(*plainSecret, [&](ProtoReader& sr, uint32_t sf, uint32_t swt) {
        if (sf == 1 && swt == 2) {
            (void)sr.readBytesVec(session.sessionKey);
        } else if (sf == 2 && swt == 2) {
            (void)sr.readBytesVec(session.sessionTicket);
        } else if (sf == 3 && swt == 0) {
            (void)sr.readU32(session.expiration);
        } else {
            (void)sr.skipField(swt);
        }
    });
    if (session.sessionKey.empty() || session.sessionTicket.empty()) {
        return std::unexpected("Incomplete SsoKeyExchange response secret");
    }
    return session;
}

std::expected<std::vector<uint8_t>, std::string> buildNtLoginEasyLoginRequest(
    uint64_t uin,
    std::string_view deviceName,
    std::span<const uint8_t, 16> guid,
    const platform::ClientProfile& profile,
    const KeyExchangeSession& session,
    std::span<const uint8_t> a1Ticket,
    std::string_view cookie) {
    if (session.sessionKey.empty() || session.sessionTicket.empty()) {
        return std::unexpected("KeyExchangeSession is not initialized");
    }
    if (a1Ticket.empty()) {
        return std::unexpected("A1 ticket is required for EasyLogin");
    }

    ProtoWriter easyBody;
    easyBody.bytesField(1, a1Ticket);

    ProtoWriter common;
    common.nestedField(
        1,
        [&](ProtoWriter& head) {
            head.nestedField(1, [&](ProtoWriter& user) { user.stringField(1, std::to_string(uin)); }, true);
            head.nestedField(
                2,
                [&](ProtoWriter& cli) {
                    cli.stringField(1, profile.osName);
                    cli.stringField(2, deviceName);
                    cli.varintField(3, platformEnumForProfile(profile));
                    cli.bytesField(4, guid);
                },
                true);
            head.nestedField(
                3,
                [&](ProtoWriter& app) {
                    app.stringField(1, profile.kernel);
                    app.signedVarintField(2, profile.appId);
                    app.stringField(3, profile.packageName);
                    app.stringField(5, profile.qua);
                },
                true);
            head.nestedField(
                5,
                [&](ProtoWriter& ck) {
                    if (!cookie.empty()) {
                        ck.stringField(1, cookie);
                    }
                },
                true);
            head.nestedField(7, [](ProtoWriter& sdk) { sdk.varintField(1, 1); }, true);
        },
        true);
    common.bytesField(2, easyBody.data());

    auto encBuffer = aesGcmEncrypt(common.data(), session.sessionKey);
    if (!encBuffer.has_value()) {
        return std::unexpected(encBuffer.error());
    }

    ProtoWriter forward;
    forward.bytesField(1, session.sessionTicket);
    forward.bytesField(3, *encBuffer);
    forward.varintField(4, 1);
    return forward.take();
}

std::expected<NtLoginEasyResult, std::string> parseNtLoginEasyLoginResponse(
    std::span<const uint8_t> responsePayload,
    const KeyExchangeSession& session) {
    if (session.sessionKey.empty()) {
        return std::unexpected("KeyExchangeSession is not initialized");
    }
    std::vector<uint8_t> encBuffer;
    parseProtoLoop(responsePayload, [&](ProtoReader& r, uint32_t f, uint32_t wt) {
        if (f == 3 && wt == 2) {
            (void)r.readBytesVec(encBuffer);
        } else {
            (void)r.skipField(wt);
        }
    });
    if (encBuffer.empty()) {
        return std::unexpected("NTLoginForwardRequest missing encrypted Buffer");
    }

    auto plain = aesGcmDecrypt(encBuffer, session.sessionKey);
    if (!plain.has_value()) {
        return std::unexpected(plain.error());
    }

    std::span<const uint8_t> headSpan;
    std::span<const uint8_t> bodySpan;
    parseProtoLoop(*plain, [&](ProtoReader& cr, uint32_t cf, uint32_t cwt) {
        if (cf == 1 && cwt == 2) {
            (void)cr.readBytes(headSpan);
        } else if (cf == 2 && cwt == 2) {
            (void)cr.readBytes(bodySpan);
        } else {
            (void)cr.skipField(cwt);
        }
    });

    NtLoginEasyResult out;
    parseProtoLoop(headSpan, [&](ProtoReader& hr, uint32_t hf, uint32_t hwt) {
        if (hf == 4 && hwt == 2) {
            std::span<const uint8_t> errSpan;
            if (hr.readBytes(errSpan)) {
                parseProtoLoop(errSpan, [&](ProtoReader& er, uint32_t ef, uint32_t ewt) {
                    if (ef == 1 && ewt == 0) {
                        (void)er.readU64(out.errCode);
                    } else if (ef == 2 && ewt == 2) {
                        (void)er.readString(out.tipsTitle);
                    } else if (ef == 3 && ewt == 2) {
                        (void)er.readString(out.tipsContent);
                    } else {
                        (void)er.skipField(ewt);
                    }
                });
            }
        } else if (hf == 5 && hwt == 2) {
            std::span<const uint8_t> ckSpan;
            if (hr.readBytes(ckSpan)) {
                parseProtoLoop(ckSpan, [&](ProtoReader& ckr, uint32_t ckf, uint32_t ckwt) {
                    if (ckf == 1 && ckwt == 2) {
                        (void)ckr.readString(out.cookie);
                    } else {
                        (void)ckr.skipField(ckwt);
                    }
                });
            }
        } else {
            (void)hr.skipField(hwt);
        }
    });

    parseProtoLoop(bodySpan, [&](ProtoReader& br, uint32_t bf, uint32_t bwt) {
        if (bf == 1 && bwt == 2) {
            std::span<const uint8_t> tSpan;
            if (br.readBytes(tSpan)) {
                parseProtoLoop(tSpan, [&](ProtoReader& tr, uint32_t tf, uint32_t twt) {
                    if (tf == 3 && twt == 2) {
                        (void)tr.readBytesVec(out.tickets.a1);
                    } else if (tf == 4 && twt == 2) {
                        (void)tr.readBytesVec(out.tickets.a2);
                    } else if (tf == 5 && twt == 2) {
                        (void)tr.readBytesVec(out.tickets.d2);
                    } else if (tf == 6 && twt == 2) {
                        (void)tr.readBytesVec(out.tickets.d2Key);
                    } else if (tf == 13 && twt == 2) {
                        (void)tr.readBytesVec(out.tickets.noPicSig);
                    } else if (tf == 14 && twt == 2) {
                        (void)tr.readBytesVec(out.tickets.a1Key);
                    } else if (tf == 17 && twt == 2) {
                        (void)tr.readBytesVec(out.tickets.a2Key);
                    } else {
                        (void)tr.skipField(twt);
                    }
                });
            }
        } else if (bf == 3 && bwt == 2) {
            std::span<const uint8_t> secSpan;
            if (br.readBytes(secSpan)) {
                parseProtoLoop(secSpan, [&](ProtoReader& sr, uint32_t sf, uint32_t swt) {
                    if (sf == 2 && swt == 2) {
                        (void)sr.readBytesVec(out.unusualDeviceCheckSig);
                    } else {
                        (void)sr.skipField(swt);
                    }
                });
            }
        } else {
            (void)br.skipField(bwt);
        }
    });
    return out;
}

}  // namespace deepsuki::qqnt::wtlogin
