module;
#include <openssl/crypto.h>
#include <cstdint>
#include <vector>

export module deepsuki.qqnt.wtlogin.sensitive_vector;

export namespace deepsuki::qqnt::wtlogin::detail {

struct SensitiveVector {
    std::vector<std::uint8_t> bytes;
    ~SensitiveVector() {
        if (!bytes.empty()) OPENSSL_cleanse(bytes.data(), bytes.size());
    }
};

} // namespace deepsuki::qqnt::wtlogin::detail
