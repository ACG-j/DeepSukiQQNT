module;
#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.wtlogin.request_envelope;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.codec.wire;
import deepsuki.qqnt.wtlogin.qr_attempt;

export namespace deepsuki::qqnt::wtlogin::detail {

bool validProfile(const platform::ClientProfile& profile);
std::span<const std::uint8_t> resolveServerPub(const platform::ClientProfile& profile);
void writeWtLoginPrefix(codec::Writer& payload, std::uint16_t command,
                        std::uint32_t uin, const platform::ClientProfile& profile);
std::expected<std::vector<std::uint8_t>, std::string>
wrapWtLogin(const platform::ClientProfile& profile, const TransEmp31Request& attempt,
            std::uint16_t command, std::uint32_t uin, std::span<const std::uint8_t> plain);
void writeStr16(codec::Writer& w, std::string_view s);

} // namespace deepsuki::qqnt::wtlogin::detail
