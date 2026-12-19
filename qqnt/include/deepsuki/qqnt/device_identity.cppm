module;
#include <array>
#include <cstdint>
#include <expected>
#include <string>

export module deepsuki.qqnt.device_identity;

export namespace deepsuki::qqnt {

struct DeviceIdentity {
    std::array<std::uint8_t, 16> guid{};
    std::string deviceName{"DeepSuki-QQNT"};

    static std::expected<DeviceIdentity, std::string> generateRandom(
        std::string deviceName = "DeepSuki-QQNT");
};

} // namespace deepsuki::qqnt
