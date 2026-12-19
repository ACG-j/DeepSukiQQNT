#ifdef DEEPSUKI_QQNT_MODULES
module;
#include <zlib.h>

module deepsuki.qqnt.util.qr_code;
import std;
#else
#include "deepsuki/qqnt/util/qr_code.hpp"

#include <zlib.h>
#include <algorithm>
#include <array>
#include <span>
#endif

namespace deepsuki::qqnt::util::qr_detail {
namespace {

void writeBe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
}

void writePngChunk(
    std::vector<std::uint8_t>& out,
    const char (&type)[5],
    std::span<const std::uint8_t> data) {
    writeBe32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t typeOffset = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    const uLong crc = crc32(
        0L,
        reinterpret_cast<const Bytef*>(out.data() + typeOffset),
        static_cast<uInt>(4 + data.size()));
    writeBe32(out, static_cast<std::uint32_t>(crc));
}

}  // namespace

std::string renderTerminal(MatrixView qr, TerminalQrStyle style, int quietZone) {
    const int qz = std::clamp(quietZone, 0, 8);
    const int total = qr.size + qz * 2;
    auto isDark = [qr, qz](int x, int y) noexcept -> bool {
        return qr.module(x - qz, y - qz);
    };

    std::string out;
    out.reserve(static_cast<std::size_t>(total * (total + 16)));
    for (int y = 0; y < total; y += 2) {
        for (int x = 0; x < total; ++x) {
            const bool top = isDark(x, y);
            const bool bottom = (y + 1 < total) ? isDark(x, y + 1) : false;

            if (style == TerminalQrStyle::AsciiCompat) {
                if (top && bottom) out.push_back('#');
                else if (top) out.push_back('^');
                else if (bottom) out.push_back('.');
                else out.push_back(' ');
            } else if (style == TerminalQrStyle::PlainHalfBlock) {
                if (top && bottom) out.append("\xE2\x96\x88");       // █
                else if (top) out.append("\xE2\x96\x80");            // ▀
                else if (bottom) out.append("\xE2\x96\x84");         // ▄
                else out.push_back(' ');
            } else {
                // High-contrast ANSI black (bg 40 / fg 30) and bright white (bg 107).
                // Emit U+2588 with fg=30 so stripped/copied output still renders dark blocks cleanly.
                if (top && bottom) out.append("\x1b[40m\x1b[30m\xE2\x96\x88");
                else if (!top && !bottom) out.append("\x1b[107m ");
                else if (top && !bottom) out.append("\x1b[30;107m\xE2\x96\x80");
                else out.append("\x1b[30;107m\xE2\x96\x84");
            }
        }
        if (style == TerminalQrStyle::ColorHalfBlock) {
            out.append("\x1b[0m");
        }
        out.push_back('\n');
    }
    return out;
}

std::expected<std::vector<std::uint8_t>, std::string> encodePng(
    MatrixView qr,
    int scale,
    int quietZone) {
    if (qr.size <= 0 || scale <= 0 || quietZone < 0) {
        return std::unexpected("qr: invalid PNG parameters");
    }
    const int dim = (qr.size + quietZone * 2) * scale;
    if (dim > 4096) {
        return std::unexpected("qr: PNG dimensions too large");
    }

    // 8-bit grayscale scanlines: filter byte (0) + dim grayscale pixels per row.
    const std::size_t rowStride = 1 + static_cast<std::size_t>(dim);
    std::vector<std::uint8_t> raw(rowStride * static_cast<std::size_t>(dim), 0xFFU);
    for (int py = 0; py < dim; ++py) {
        const std::size_t rowOff = static_cast<std::size_t>(py) * rowStride;
        raw[rowOff] = 0;
        const int my = py / scale - quietZone;
        for (int px = 0; px < dim; ++px) {
            const int mx = px / scale - quietZone;
            if (qr.module(mx, my)) {
                raw[rowOff + 1 + static_cast<std::size_t>(px)] = 0x00U;
            }
        }
    }

    uLongf compBound = compressBound(static_cast<uLong>(raw.size()));
    std::vector<std::uint8_t> compressed(static_cast<std::size_t>(compBound));
    const int zrc = compress2(
        compressed.data(),
        &compBound,
        raw.data(),
        static_cast<uLong>(raw.size()),
        Z_BEST_SPEED);
    if (zrc != Z_OK) {
        return std::unexpected("qr: zlib PNG compression failed");
    }
    compressed.resize(static_cast<std::size_t>(compBound));

    std::vector<std::uint8_t> png;
    static constexpr std::array<std::uint8_t, 8> kPngSig{
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    png.insert(png.end(), kPngSig.begin(), kPngSig.end());

    std::vector<std::uint8_t> ihdr;
    writeBe32(ihdr, static_cast<std::uint32_t>(dim));
    writeBe32(ihdr, static_cast<std::uint32_t>(dim));
    ihdr.push_back(8);  // bit depth 8
    ihdr.push_back(0);  // color type 0 (grayscale)
    ihdr.push_back(0);  // compression
    ihdr.push_back(0);  // filter
    ihdr.push_back(0);  // interlace
    writePngChunk(png, "IHDR", ihdr);
    writePngChunk(png, "IDAT", compressed);
    writePngChunk(png, "IEND", {});
    return png;
}

} // namespace deepsuki::qqnt::util::qr_detail
