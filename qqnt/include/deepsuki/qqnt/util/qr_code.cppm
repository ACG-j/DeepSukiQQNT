#ifdef DEEPSUKI_QQNT_MODULES
module;
#endif
#include <cstddef>
#include <cstdint>
#include <span>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#ifdef DEEPSUKI_QQNT_MODULES
export module deepsuki.qqnt.util.qr_code;

export
#endif
namespace deepsuki::qqnt::util {

enum class TerminalQrStyle {
    ColorHalfBlock,  // ANSI black/bright-white half-blocks (high contrast in dark & light terminals)
    PlainHalfBlock,  // UTF-8 half-blocks without ANSI color escapes
    AsciiCompat,     // Pure 7-bit ASCII (@, ^, ., space)
};

// Clean-room ISO/IEC 18004 QR Code encoder (Byte mode, Error Correction Level L, Versions 1..15)
// with terminal rendering and ZLIB PNG export. Never logs or embeds input strings into output paths.
class QrCode {
public:
    static std::expected<QrCode, std::string> encodeText(std::string_view text);

    [[nodiscard]] int version() const noexcept { return version_; }
    [[nodiscard]] int size() const noexcept { return size_; }
    [[nodiscard]] bool module(int x, int y) const noexcept;

    [[nodiscard]] std::string renderTerminal(
        TerminalQrStyle style = TerminalQrStyle::ColorHalfBlock,
        int quietZone = 2) const;

    [[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> encodePng(
        int scale = 8,
        int quietZone = 4) const;

private:
    int version_{0};
    int size_{0};
    std::vector<std::uint8_t> modules_;  // size_ * size_, 1 = dark, 0 = light
};

}  // namespace deepsuki::qqnt::util

// Internal declarations are shared by the four implementation units, never exported.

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

// Borrow a completed row-major matrix for synchronous, read-only access.
struct MatrixView {
    int size;
    std::span<const std::uint8_t> modules;

    [[nodiscard]] bool module(int x, int y) const noexcept {
        if (x < 0 || x >= size || y < 0 || y >= size) {
            return false;
        }
        return modules[static_cast<std::size_t>(y * size + x)] != 0;
    }
};

// Read-only consumers of a completed symbol; neither renderer owns or mutates its matrix.
[[nodiscard]] std::string renderTerminal(MatrixView qr, TerminalQrStyle style, int quietZone);
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> encodePng(
    MatrixView qr, int scale, int quietZone);

} // namespace deepsuki::qqnt::util::qr_detail
