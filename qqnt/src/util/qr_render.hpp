#pragma once

#include "qr_matrix_view.hpp"

#include <expected>
#include <string>
#include <vector>

namespace deepsuki::qqnt::util {

enum class TerminalQrStyle;

} // namespace deepsuki::qqnt::util

namespace deepsuki::qqnt::util::qr_detail {

// Read-only consumers of a completed symbol; neither renderer owns or mutates its matrix.
[[nodiscard]] std::string renderTerminal(MatrixView qr, TerminalQrStyle style, int quietZone);
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> encodePng(
    MatrixView qr, int scale, int quietZone);

} // namespace deepsuki::qqnt::util::qr_detail
