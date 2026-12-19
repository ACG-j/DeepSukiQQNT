module;
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

export module deepsuki.qqnt.msf.sso_credentials;
import std;
import deepsuki.qqnt.msf.sso_frame_codec;

export namespace deepsuki::qqnt::msf::detail {

// Owns the identity and secret-material boundary for SSO. Frame construction
// remains in SsoFrameCodec; this object keeps credential mutations out of the
// transport orchestration and preserves the codec as the sole secret owner.
class SsoCredentials {
public:
    explicit SsoCredentials(const std::array<std::uint8_t, 16>& guid);
    ~SsoCredentials();
    SsoCredentials(const SsoCredentials&) = delete;
    SsoCredentials& operator=(const SsoCredentials&) = delete;

    void setCredentials(std::uint64_t uin, std::string uid,
                        std::vector<std::uint8_t> a2, std::vector<std::uint8_t> d2,
                        const std::array<std::uint8_t, 16>& d2Key);
    void setIdentity(std::uint64_t uin, std::string uid);
    void setDeviceGuid(const std::array<std::uint8_t, 16>& guid);
    void clearCredentials();
    void clearSecrets() noexcept;

    bool hasCredentials() const noexcept;
    SsoFrameCodec& frames() noexcept;
    const SsoFrameCodec& frames() const noexcept;

private:
    SsoFrameCodec frames_;
};

} // namespace deepsuki::qqnt::msf::detail


namespace deepsuki::qqnt::msf::detail {

SsoCredentials::SsoCredentials(const std::array<std::uint8_t, 16>& guid) : frames_(guid) {}

SsoCredentials::~SsoCredentials() = default;

void SsoCredentials::setCredentials(
    std::uint64_t uin, std::string uid, std::vector<std::uint8_t> a2,
    std::vector<std::uint8_t> d2, const std::array<std::uint8_t, 16>& d2Key) {
    frames_.setCredentials(uin, std::move(uid), std::move(a2), std::move(d2), d2Key);
}

void SsoCredentials::setIdentity(std::uint64_t uin, std::string uid) {
    frames_.setIdentity(uin, std::move(uid));
}

void SsoCredentials::setDeviceGuid(const std::array<std::uint8_t, 16>& guid) {
    frames_.setDeviceGuid(guid);
}

void SsoCredentials::clearCredentials() {
    frames_.clearCredentials();
}

void SsoCredentials::clearSecrets() noexcept {
    frames_.clearSecrets();
}

bool SsoCredentials::hasCredentials() const noexcept {
    return frames_.hasCredentials();
}

SsoFrameCodec& SsoCredentials::frames() noexcept {
    return frames_;
}

const SsoFrameCodec& SsoCredentials::frames() const noexcept {
    return frames_;
}

} // namespace deepsuki::qqnt::msf::detail
