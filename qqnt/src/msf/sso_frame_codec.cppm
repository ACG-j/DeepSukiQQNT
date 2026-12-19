module;
#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.msf.sso_frame_codec;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.platform.profile;

export namespace deepsuki::qqnt::msf::detail {

// Owns the current identity and secret material used by the frame codec.
// Mutations and frame encoding/decoding are confined to the transport loop.
class SsoFrameCodec {
public:
    explicit SsoFrameCodec(const std::array<std::uint8_t, 16>& guid);
    ~SsoFrameCodec();
    SsoFrameCodec(const SsoFrameCodec&) = delete;
    SsoFrameCodec& operator=(const SsoFrameCodec&) = delete;

    void setCredentials(std::uint64_t uin, std::string uid,
                        std::vector<std::uint8_t> a2, std::vector<std::uint8_t> d2,
                        const std::array<std::uint8_t, 16>& d2Key);
    void setIdentity(std::uint64_t uin, std::string uid);
    void setDeviceGuid(const std::array<std::uint8_t, 16>& guid);
    void clearCredentials();
    void clearSecrets() noexcept;

    bool hasCredentials() const noexcept { return hasCredentials_; }
    const std::string& uin() const noexcept { return uinString; }
    const std::string& machineId() const noexcept { return guidHex; }
    std::vector<std::uint8_t> encode(const SsoRequestOptions& options, std::int32_t seq,
                                     const codec::SecInfo& secInfo,
                                     const platform::ClientProfile& profile) const;
    std::vector<std::uint8_t> heartbeat(std::int32_t seq) const;
    std::optional<codec::SsoResponse> decode(std::span<const std::uint8_t> frame) const;

private:
    std::string guidHex;
    std::string uinString{"0"};
    std::string uid;
    std::vector<std::uint8_t> a2;
    std::vector<std::uint8_t> d2;
    std::array<std::uint8_t, 16> d2Key{};
    bool hasCredentials_{false};
};

} // namespace deepsuki::qqnt::msf::detail
