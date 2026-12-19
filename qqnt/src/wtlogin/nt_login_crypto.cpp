module;
#include <cstdint>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/obj_mac.h>
#include <openssl/param_build.h>
#include <openssl/rand.h>

module deepsuki.qqnt.wtlogin.nt_login;
import std;

namespace deepsuki::qqnt::wtlogin {
namespace {

struct EvpPkeyDeleter {
    void operator()(EVP_PKEY* p) const noexcept { EVP_PKEY_free(p); }
};
struct EvpPkeyCtxDeleter {
    void operator()(EVP_PKEY_CTX* p) const noexcept { EVP_PKEY_CTX_free(p); }
};
struct EvpCipherCtxDeleter {
    void operator()(EVP_CIPHER_CTX* p) const noexcept { EVP_CIPHER_CTX_free(p); }
};
struct BnDeleter {
    void operator()(BIGNUM* p) const noexcept { BN_clear_free(p); }
};
struct OsslParamBldDeleter {
    void operator()(OSSL_PARAM_BLD* p) const noexcept { OSSL_PARAM_BLD_free(p); }
};
struct OsslParamDeleter {
    void operator()(OSSL_PARAM* p) const noexcept { OSSL_PARAM_free(p); }
};

using EvpPkeyPtr = std::unique_ptr<EVP_PKEY, EvpPkeyDeleter>;
using EvpPkeyCtxPtr = std::unique_ptr<EVP_PKEY_CTX, EvpPkeyCtxDeleter>;
using EvpCipherCtxPtr = std::unique_ptr<EVP_CIPHER_CTX, EvpCipherCtxDeleter>;
using BnPtr = std::unique_ptr<BIGNUM, BnDeleter>;
using ParamBldPtr = std::unique_ptr<OSSL_PARAM_BLD, OsslParamBldDeleter>;
using ParamPtr = std::unique_ptr<OSSL_PARAM, OsslParamDeleter>;

}  // namespace

std::expected<P256KeyPair, std::string> generateP256KeyPair() {
    EvpPkeyCtxPtr kctx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
    if (!kctx || EVP_PKEY_keygen_init(kctx.get()) <= 0) {
        return std::unexpected("EVP_PKEY_keygen_init failed for prime256v1");
    }
    if (EVP_PKEY_CTX_set_ec_paramgen_curve_nid(kctx.get(), NID_X9_62_prime256v1) <= 0) {
        return std::unexpected("EVP_PKEY_CTX_set_ec_paramgen_curve_nid failed");
    }

    EVP_PKEY* rawKey = nullptr;
    if (EVP_PKEY_keygen(kctx.get(), &rawKey) <= 0 || rawKey == nullptr) {
        return std::unexpected("EVP_PKEY_keygen failed");
    }
    EvpPkeyPtr pkey(rawKey);

    P256KeyPair out;
    size_t pubLen = 0;
    if (EVP_PKEY_get_octet_string_param(
            pkey.get(),
            OSSL_PKEY_PARAM_ENCODED_PUBLIC_KEY,
            out.publicUncompressed.data(),
            out.publicUncompressed.size(),
            &pubLen) <= 0 ||
        pubLen != out.publicUncompressed.size()) {
        return std::unexpected("Failed to export P-256 public point");
    }

    BIGNUM* rawPriv = nullptr;
    if (EVP_PKEY_get_bn_param(pkey.get(), OSSL_PKEY_PARAM_PRIV_KEY, &rawPriv) <= 0 || !rawPriv) {
        return std::unexpected("Failed to export P-256 private scalar");
    }
    BnPtr privBn(rawPriv);
    if (BN_bn2binpad(privBn.get(), out.privateScalar.data(), static_cast<int>(out.privateScalar.size())) !=
        static_cast<int>(out.privateScalar.size())) {
        return std::unexpected("Failed to serialize 32-byte P-256 private scalar");
    }
    return out;
}

std::expected<std::array<uint8_t, 32>, std::string> deriveP256SharedSecret(
    const P256KeyPair& selfKeyPair,
    std::span<const uint8_t> peerPublicUncompressed) {
    if (peerPublicUncompressed.size() != 65 || peerPublicUncompressed[0] != 0x04U) {
        return std::unexpected("Peer P-256 public key must be 65-byte uncompressed point");
    }

    BnPtr privBn(BN_bin2bn(selfKeyPair.privateScalar.data(), static_cast<int>(selfKeyPair.privateScalar.size()), nullptr));
    if (!privBn) {
        return std::unexpected("Invalid self private scalar");
    }

    auto makeKeyFromParams = [](const std::function<bool(OSSL_PARAM_BLD*)>& fill) -> EvpPkeyPtr {
        ParamBldPtr bld(OSSL_PARAM_BLD_new());
        if (!bld || !OSSL_PARAM_BLD_push_utf8_string(bld.get(), OSSL_PKEY_PARAM_GROUP_NAME, "prime256v1", 0)) {
            return nullptr;
        }
        if (!fill(bld.get())) {
            return nullptr;
        }
        ParamPtr params(OSSL_PARAM_BLD_to_param(bld.get()));
        if (!params) {
            return nullptr;
        }
        EvpPkeyCtxPtr fromCtx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
        EVP_PKEY* raw = nullptr;
        if (!fromCtx || EVP_PKEY_fromdata_init(fromCtx.get()) <= 0 ||
            EVP_PKEY_fromdata(fromCtx.get(), &raw, EVP_PKEY_KEYPAIR, params.get()) <= 0) {
            return nullptr;
        }
        return EvpPkeyPtr(raw);
    };

    EvpPkeyPtr selfKey = makeKeyFromParams([&](OSSL_PARAM_BLD* bld) {
        return OSSL_PARAM_BLD_push_BN(bld, OSSL_PKEY_PARAM_PRIV_KEY, privBn.get()) > 0 &&
               OSSL_PARAM_BLD_push_octet_string(
                   bld,
                   OSSL_PKEY_PARAM_PUB_KEY,
                   selfKeyPair.publicUncompressed.data(),
                   selfKeyPair.publicUncompressed.size()) > 0;
    });
    if (!selfKey) {
        return std::unexpected("Failed to reconstruct self P-256 key");
    }

    ParamBldPtr peerBld(OSSL_PARAM_BLD_new());
    if (!peerBld ||
        !OSSL_PARAM_BLD_push_utf8_string(peerBld.get(), OSSL_PKEY_PARAM_GROUP_NAME, "prime256v1", 0) ||
        !OSSL_PARAM_BLD_push_octet_string(
            peerBld.get(), OSSL_PKEY_PARAM_PUB_KEY, peerPublicUncompressed.data(), peerPublicUncompressed.size())) {
        return std::unexpected("Failed to build peer P-256 params");
    }
    ParamPtr peerParams(OSSL_PARAM_BLD_to_param(peerBld.get()));
    EvpPkeyCtxPtr peerFromCtx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
    EVP_PKEY* rawPeer = nullptr;
    if (!peerParams || !peerFromCtx || EVP_PKEY_fromdata_init(peerFromCtx.get()) <= 0 ||
        EVP_PKEY_fromdata(peerFromCtx.get(), &rawPeer, EVP_PKEY_PUBLIC_KEY, peerParams.get()) <= 0) {
        return std::unexpected("Failed to reconstruct peer P-256 public key");
    }
    EvpPkeyPtr peerKey(rawPeer);

    EvpPkeyCtxPtr dctx(EVP_PKEY_CTX_new(selfKey.get(), nullptr));
    std::array<uint8_t, 32> secret{};
    size_t secretLen = secret.size();
    if (!dctx || EVP_PKEY_derive_init(dctx.get()) <= 0 ||
        EVP_PKEY_derive_set_peer(dctx.get(), peerKey.get()) <= 0 ||
        EVP_PKEY_derive(dctx.get(), secret.data(), &secretLen) <= 0 ||
        secretLen != secret.size()) {
        return std::unexpected("P-256 ECDH derivation failed");
    }
    return secret;
}

std::expected<std::vector<uint8_t>, std::string> aesGcmEncrypt(
    std::span<const uint8_t> plaintext,
    std::span<const uint8_t> key) {
    const EVP_CIPHER* cipher = (key.size() == 16) ? EVP_aes_128_gcm() : EVP_aes_256_gcm();
    if (key.size() != 16 && key.size() != 32) {
        return std::unexpected("AES-GCM key must be 16 or 32 bytes");
    }

    std::array<uint8_t, 12> iv{};
    if (RAND_bytes(iv.data(), static_cast<int>(iv.size())) != 1) {
        return std::unexpected("RAND_bytes failed for AES-GCM IV");
    }

    EvpCipherCtxPtr ctx(EVP_CIPHER_CTX_new());
    if (!ctx ||
        EVP_EncryptInit_ex(ctx.get(), cipher, nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, static_cast<int>(iv.size()), nullptr) != 1 ||
        EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, key.data(), iv.data()) != 1) {
        return std::unexpected("EVP_EncryptInit_ex failed");
    }

    std::vector<uint8_t> out(12 + plaintext.size() + 16);
    std::copy(iv.begin(), iv.end(), out.begin());

    int len = 0;
    if (!plaintext.empty()) {
        if (EVP_EncryptUpdate(
                ctx.get(),
                out.data() + 12,
                &len,
                plaintext.data(),
                static_cast<int>(plaintext.size())) != 1) {
            return std::unexpected("EVP_EncryptUpdate failed");
        }
    }
    int finalLen = 0;
    if (EVP_EncryptFinal_ex(ctx.get(), out.data() + 12 + len, &finalLen) != 1) {
        return std::unexpected("EVP_EncryptFinal_ex failed");
    }
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, 16, out.data() + 12 + plaintext.size()) != 1) {
        return std::unexpected("EVP_CTRL_GCM_GET_TAG failed");
    }
    return out;
}

std::expected<std::vector<uint8_t>, std::string> aesGcmDecrypt(
    std::span<const uint8_t> ivCipherTag,
    std::span<const uint8_t> key) {
    if (ivCipherTag.size() < 28) {
        return std::unexpected("AES-GCM buffer shorter than 28 bytes");
    }
    const EVP_CIPHER* cipher = (key.size() == 16) ? EVP_aes_128_gcm() : EVP_aes_256_gcm();
    if (key.size() != 16 && key.size() != 32) {
        return std::unexpected("AES-GCM key must be 16 or 32 bytes");
    }

    const auto iv = ivCipherTag.subspan(0, 12);
    const size_t cipherLen = ivCipherTag.size() - 28;
    const auto cipherBytes = ivCipherTag.subspan(12, cipherLen);
    const auto tag = ivCipherTag.subspan(12 + cipherLen, 16);

    EvpCipherCtxPtr ctx(EVP_CIPHER_CTX_new());
    if (!ctx ||
        EVP_DecryptInit_ex(ctx.get(), cipher, nullptr, nullptr, nullptr) != 1 ||
        EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) != 1 ||
        EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, key.data(), iv.data()) != 1) {
        return std::unexpected("EVP_DecryptInit_ex failed");
    }

    std::vector<uint8_t> out(cipherLen);
    int len = 0;
    if (cipherLen > 0) {
        if (EVP_DecryptUpdate(
                ctx.get(),
                out.data(),
                &len,
                cipherBytes.data(),
                static_cast<int>(cipherLen)) != 1) {
            return std::unexpected("EVP_DecryptUpdate failed");
        }
    }
    if (EVP_CIPHER_CTX_ctrl(
            ctx.get(),
            EVP_CTRL_GCM_SET_TAG,
            16,
            const_cast<uint8_t*>(tag.data())) != 1) {
        return std::unexpected("EVP_CTRL_GCM_SET_TAG failed");
    }
    int finalLen = 0;
    if (EVP_DecryptFinal_ex(ctx.get(), out.data() + len, &finalLen) != 1) {
        return std::unexpected("AES-GCM authentication tag verification failed");
    }
    return out;
}

}  // namespace deepsuki::qqnt::wtlogin
