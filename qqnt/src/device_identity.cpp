module;

module deepsuki.qqnt.device_identity;
import std;

import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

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
