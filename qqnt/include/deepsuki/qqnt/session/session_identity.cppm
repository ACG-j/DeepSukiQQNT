module;
#include <cstdint>
#include <string>

export module deepsuki.qqnt.session.session_identity;
import deepsuki.qqnt.device_identity;

export namespace deepsuki::qqnt::session {

// Keep the session-facing name for existing callers.
using ::deepsuki::qqnt::DeviceIdentity;

struct AccountProfile {
    std::uint16_t faceId{0};
    std::uint8_t age{0};
    std::uint8_t gender{0};
    std::string nickname;
};

} // namespace deepsuki::qqnt::session
