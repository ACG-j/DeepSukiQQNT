#pragma once

#include <openssl/crypto.h>
#include <cstdint>
#include <vector>

namespace deepsuki::qqnt::session::detail {

// Clear transient copies of QR plaintext, login signatures and upload data.
inline void cleanseBytes(std::vector<std::uint8_t>& bytes) noexcept {
    if (!bytes.empty()) {
        OPENSSL_cleanse(bytes.data(), bytes.size());
        bytes.clear();
    }
}

} // namespace deepsuki::qqnt::session::detail
