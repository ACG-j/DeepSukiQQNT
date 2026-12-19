#ifndef DEEPSUKI_QQNT_MODULES
#include <cstdint>
#include <limits>
#include <numeric>
#else
module;
#include <version>

export module deepsuki.qqnt.util.saturating_u32;
import std;

export
#endif
namespace deepsuki::qqnt::detail {

// Only for fields whose existing contract is to clamp, not reject, overflow.
[[nodiscard]] constexpr std::uint32_t saturatingU32(std::uint64_t value) noexcept {
#if defined(__cpp_lib_saturation_arithmetic) && __cpp_lib_saturation_arithmetic >= 202603L
    return std::saturating_cast<std::uint32_t>(value);
#elif defined(__cpp_lib_saturation_arithmetic) && __cpp_lib_saturation_arithmetic >= 202311L
    // Earlier C++26 drafts (including libstdc++ 14) used this spelling.
    return std::saturate_cast<std::uint32_t>(value);
#else
    constexpr auto maxValue = std::numeric_limits<std::uint32_t>::max();
    return value > maxValue ? maxValue : static_cast<std::uint32_t>(value);
#endif
}

}  // namespace deepsuki::qqnt::detail
