module deepsuki.qqnt.protocol.contact_services:profile_wire;
import std;
import deepsuki.qqnt.protocol.contact_types;

namespace deepsuki::qqnt::protocol::contact_profile_wire {

[[nodiscard]] inline BotGender decodeGender(std::uint64_t raw) noexcept {
    if (raw == 1) {
        return BotGender::Male;
    }
    if (raw == 2) {
        return BotGender::Female;
    }
    return BotGender::Unknown;
}

}  // namespace deepsuki::qqnt::protocol::contact_profile_wire
