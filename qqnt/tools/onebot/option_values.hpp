#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace deepsuki::qqnt::cli::onebot {

bool parseHostPort(std::string_view text, std::string& host, std::uint16_t& port);
std::optional<std::array<std::uint8_t, 16>> parseGuidHex(std::string_view hex);
std::string toHex(std::span<const std::uint8_t> data);

} // namespace deepsuki::qqnt::cli::onebot
