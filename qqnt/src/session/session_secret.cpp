module;

module deepsuki.qqnt.session.session_secret;
import std;

import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::session::detail {

void cleanseBytes(std::vector<std::uint8_t>& bytes) noexcept {
    if (!bytes.empty()) {
        OPENSSL_cleanse(bytes.data(), bytes.size());
        bytes.clear();
    }
}

ScopedBytesCleanse::~ScopedBytesCleanse() { cleanseBytes(bytes_); }

ScopedKeyCleanse::~ScopedKeyCleanse() { OPENSSL_cleanse(key_.data(), key_.size()); }

} // namespace deepsuki::qqnt::session::detail
