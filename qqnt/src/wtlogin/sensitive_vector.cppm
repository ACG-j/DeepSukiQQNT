module;
#include <cstdint>
#include <vector>

export module deepsuki.qqnt.wtlogin.sensitive_vector;

import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

export namespace deepsuki::qqnt::wtlogin::detail {

struct SensitiveVector {
    std::vector<std::uint8_t> bytes;
    ~SensitiveVector() {
        if (!bytes.empty()) OPENSSL_cleanse(bytes.data(), bytes.size());
    }
};

} // namespace deepsuki::qqnt::wtlogin::detail
