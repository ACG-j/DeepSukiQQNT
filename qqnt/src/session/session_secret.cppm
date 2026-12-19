module;
#include <array>
#include <cstdint>
#include <vector>

export module deepsuki.qqnt.session.session_secret;

export namespace deepsuki::qqnt::session::detail {

// Clear transient copies of QR plaintext, login signatures and upload data.
void cleanseBytes(std::vector<std::uint8_t>& bytes) noexcept;

// Borrow only for the current scope. Wipe on every exit, including stale
// completions; neither guard takes ownership of the underlying allocation.
class ScopedBytesCleanse {
public:
    explicit ScopedBytesCleanse(std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}
    ScopedBytesCleanse(const ScopedBytesCleanse&) = delete;
    ScopedBytesCleanse& operator=(const ScopedBytesCleanse&) = delete;
    ~ScopedBytesCleanse();

private:
    std::vector<std::uint8_t>& bytes_;
};

class ScopedKeyCleanse {
public:
    explicit ScopedKeyCleanse(std::array<std::uint8_t, 16>& key) : key_(key) {}
    ScopedKeyCleanse(const ScopedKeyCleanse&) = delete;
    ScopedKeyCleanse& operator=(const ScopedKeyCleanse&) = delete;
    ~ScopedKeyCleanse();

private:
    std::array<std::uint8_t, 16>& key_;
};

} // namespace deepsuki::qqnt::session::detail
