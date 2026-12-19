#ifdef DEEPSUKI_QQNT_MODULES
module;
#include <openssl/rand.h>

module deepsuki.qqnt.device_identity;
import std;
#else
#include "deepsuki/qqnt/device_identity.hpp"

#include <openssl/rand.h>

#include <utility>
#endif

namespace deepsuki::qqnt {

std::expected<DeviceIdentity, std::string> DeviceIdentity::generateRandom(std::string deviceName) {
    DeviceIdentity dev;
    if (RAND_bytes(dev.guid.data(), static_cast<int>(dev.guid.size())) != 1) {
        return std::unexpected("device: RAND_bytes failed");
    }
    if (!deviceName.empty()) {
        dev.deviceName = std::move(deviceName);
    }
    return dev;
}

} // namespace deepsuki::qqnt
