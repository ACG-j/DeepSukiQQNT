#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace deepsuki::qqnt::util::qr_detail {

struct EncodedCodewords {
    int version;
    std::vector<std::uint8_t> bytes;
};

// Select a version, encode byte-mode data and interleave Reed-Solomon blocks.
[[nodiscard]] std::expected<EncodedCodewords, std::string> encodeCodewords(std::string_view text);

// Place codewords and function patterns, then select the mask. Returns owned row-major modules.
[[nodiscard]] std::vector<std::uint8_t> buildMatrix(
    int version, std::span<const std::uint8_t> codewords);

} // namespace deepsuki::qqnt::util::qr_detail
