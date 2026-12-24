#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

import deepsuki.qqnt.util.qr_code;

import mcpplibs.mwrap.zlib;

using namespace mcpplibs::mwrap::zlib::macros;

namespace {

using deepsuki::qqnt::util::QrCode;
using deepsuki::qqnt::util::TerminalQrStyle;

int formatMask(const QrCode& qr) {
    constexpr std::array<std::uint32_t, 8> levelL{
        0x77c4, 0x72f3, 0x7daa, 0x789d, 0x662f, 0x6318, 0x6c41, 0x6976,
    };
    constexpr std::array<int, 8> columnY{0, 1, 2, 3, 4, 5, 7, 8};
    std::uint32_t format = 0;
    for (std::size_t i = 0; i < columnY.size(); ++i) {
        format |= static_cast<std::uint32_t>(qr.module(8, columnY[i])) << i;
    }
    format |= static_cast<std::uint32_t>(qr.module(7, 8)) << 8;
    for (int x = 0; x < 6; ++x) {
        format |= static_cast<std::uint32_t>(qr.module(x, 8)) << (14 - x);
    }
    const auto found = std::find(levelL.begin(), levelL.end(), format);
    REQUIRE(found != levelL.end());
    return static_cast<int>(found - levelL.begin());
}

bool invertModule(int mask, int x, int y) {
    const int xy = x * y;
    const std::array<int, 8> rules{
        (x + y) % 2, y % 2, x % 3, (x + y) % 3, (x / 3 + y / 2) % 2,
        xy % 2 + xy % 3, (xy % 2 + xy % 3) % 2, ((x + y) % 2 + xy % 3) % 2,
    };
    return rules[static_cast<std::size_t>(mask)] == 0;
}

void pushBit(std::span<std::uint8_t> bytes, std::size_t index, bool bit) {
    bytes[index / 8] |= static_cast<std::uint8_t>(static_cast<unsigned>(bit) << (7 - index % 8));
}

std::uint32_t readBe32(std::span<const std::uint8_t> bytes) {
    std::uint32_t value = 0;
    for (auto byte : bytes.first(4)) {
        value = (value << 8) | byte;
    }
    return value;
}

} // namespace

TEST_CASE("QR version 1 recovers the exact byte-mode stream and parity", "[qr_split]") {
    const auto qr = QrCode::encodeText(std::string_view("A\0\xff", 3));
    REQUIRE(qr.has_value());
    REQUIRE(qr->version() == 1);
    REQUIRE(qr->size() == 21);
    CHECK_FALSE(qr->module(-1, 0));
    CHECK_FALSE(qr->module(0, qr->size()));

    // Byte mode/count, binary payload, terminator, alternating pad and seven RS bytes.
    constexpr std::array<std::uint8_t, 26> expected{
        0x40, 0x34, 0x10, 0x0f, 0xf0, 0xec, 0x11, 0xec, 0x11, 0xec, 0x11, 0xec, 0x11,
        0xec, 0x11, 0xec, 0x11, 0xec, 0x11, 0x8c, 0x15, 0xe7, 0x79, 0x04, 0x60, 0x05,
    };
    const int mask = formatMask(*qr);
    std::array<std::uint8_t, expected.size()> recovered{};
    std::size_t index = 0;
    bool upwards = true;
    for (int right = 20; right > 0; right -= 2, upwards = !upwards) {
        if (right == 6) {
            --right; // Timing column is not part of a data stripe.
        }
        for (int row = 0; row < 21; ++row) {
            const int y = upwards ? 20 - row : row;
            for (const int x : {right, right - 1}) {
                // The three corners include separators and format bits; version 1 has no alignment pattern.
                if (y == 6 || (x < 9 && (y < 9 || y >= 13)) || (x >= 13 && y < 9)) {
                    continue;
                }
                REQUIRE(index < recovered.size() * 8);
                pushBit(recovered, index++, qr->module(x, y) != invertModule(mask, x, y));
            }
        }
    }
    CHECK(index == recovered.size() * 8);
    CHECK((recovered == expected));
}

TEST_CASE("QR capacity changes count width and version 15 interleaves unequal blocks", "[qr_split]") {
    const auto empty = QrCode::encodeText({});
    REQUIRE_FALSE(empty.has_value());
    CHECK(empty.error() == "qr: input text must not be empty");

    const auto v9 = QrCode::encodeText(std::string(230, 'x'));
    const auto v10 = QrCode::encodeText(std::string(231, 'x'));
    REQUIRE(v9.has_value());
    REQUIRE(v10.has_value());
    CHECK(v9->version() == 9);
    CHECK(v10->version() == 10);

    std::string payload;
    for (int i = 0; i < 520; ++i) {
        payload.push_back(static_cast<char>(0x21 + i % 90));
    }
    const auto qr = QrCode::encodeText(payload);
    REQUIRE(qr.has_value());
    REQUIRE(qr->version() == 15);
    REQUIRE(qr->size() == 77);
    const auto overflow = QrCode::encodeText(payload + 'x');
    REQUIRE_FALSE(overflow.has_value());
    CHECK(overflow.error() == "qr: input exceeds version 15 capacity");

    std::uint32_t topRight = 0;
    std::uint32_t bottomLeft = 0;
    for (int bit = 0; bit < 18; ++bit) {
        const int x = 66 + bit % 3;
        const int y = bit / 3;
        topRight |= static_cast<std::uint32_t>(qr->module(x, y)) << bit;
        bottomLeft |= static_cast<std::uint32_t>(qr->module(y, x)) << bit;
    }
    CHECK(topRight == 0xf928);
    CHECK(bottomLeft == 0xf928);

    // The first two codewords of each of the six blocks appear in the rightmost stripe.
    constexpr std::array<std::uint8_t, 12> expected{
        0x40, 0x57, 0x27, 0xf7, 0xc6, 0x96, 0x20, 0x67, 0x37, 0x07, 0xd6, 0xa6,
    };
    std::array<std::uint8_t, expected.size()> recovered{};
    const int mask = formatMask(*qr);
    for (std::size_t bit = 0; bit < recovered.size() * 8; ++bit) {
        const int x = 76 - static_cast<int>(bit % 2);
        const int y = 76 - static_cast<int>(bit / 2);
        pushBit(recovered, bit, qr->module(x, y) != invertModule(mask, x, y));
    }
    CHECK((recovered == expected));
}

TEST_CASE("QR terminal renderers preserve quiet zones, glyphs and odd final rows", "[qr_split]") {
    const auto qr = QrCode::encodeText("synthetic");
    REQUIRE(qr.has_value());
    const auto ascii = qr->renderTerminal(TerminalQrStyle::AsciiCompat, 1);
    const auto plain = qr->renderTerminal(TerminalQrStyle::PlainHalfBlock, 1);
    const auto color = qr->renderTerminal(TerminalQrStyle::ColorHalfBlock, 1);
    // Boolean assertions intentionally keep QR art and ANSI escapes out of diagnostics.
    CHECK((ascii.starts_with(" .......")));
    CHECK((plain.starts_with(" \xE2\x96\x84\xE2\x96\x84")));
    CHECK((color.starts_with("\x1b[107m \x1b[30;107m\xE2\x96\x84")));
    CHECK((color.ends_with("\x1b[0m\n")));
    CHECK(std::count(ascii.begin(), ascii.end(), '\n') == 12);
    CHECK(ascii.size() == 12 * 24);

    const auto noQuiet = qr->renderTerminal(TerminalQrStyle::AsciiCompat, 0);
    CHECK((noQuiet == qr->renderTerminal(TerminalQrStyle::AsciiCompat, -1)));
    CHECK((qr->renderTerminal(TerminalQrStyle::AsciiCompat, 8) ==
           qr->renderTerminal(TerminalQrStyle::AsciiCompat, 9)));
    REQUIRE(noQuiet.size() == 11 * 22);
    const auto lastRow = std::string_view(noQuiet).substr(10 * 22, 21);
    CHECK((lastRow.starts_with("^^^^^^^")));
    CHECK((lastRow.find_first_not_of("^ ") == std::string_view::npos));
}

TEST_CASE("QR PNG contains framed grayscale scanlines and preserves parameter errors", "[qr_split]") {
    const auto qr = QrCode::encodeText("synthetic");
    REQUIRE(qr.has_value());
    for (const auto& bad : {qr->encodePng(0, 1), qr->encodePng(2, -1), QrCode{}.encodePng(2, 1)}) {
        REQUIRE_FALSE(bad.has_value());
        CHECK(bad.error() == "qr: invalid PNG parameters");
    }
    const auto tooLarge = qr->encodePng(200, 1);
    REQUIRE_FALSE(tooLarge.has_value());
    CHECK(tooLarge.error() == "qr: PNG dimensions too large");

    const auto png = qr->encodePng(2, 1);
    REQUIRE(png.has_value());
    constexpr std::array<std::uint8_t, 8> signature{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    REQUIRE(png->size() >= signature.size());
    CHECK(std::equal(signature.begin(), signature.end(), png->begin()));
    auto remaining = std::span<const std::uint8_t>(*png).subspan(signature.size());
    std::span<const std::uint8_t> compressed;
    for (const std::string_view name : {"IHDR", "IDAT", "IEND"}) {
        REQUIRE(remaining.size() >= 12);
        const std::size_t size = readBe32(remaining);
        REQUIRE(size <= remaining.size() - 12);
        CHECK(std::equal(name.begin(), name.end(), remaining.begin() + 4));
        CHECK(crc32(0, remaining.data() + 4, static_cast<uInt>(4 + size)) ==
              readBe32(remaining.subspan(8 + size)));
        const auto data = remaining.subspan(8, size);
        if (name == "IHDR") {
            constexpr std::array<std::uint8_t, 13> header{0, 0, 0, 46, 0, 0, 0, 46, 8, 0, 0, 0, 0};
            CHECK(std::equal(header.begin(), header.end(), data.begin(), data.end()));
        } else if (name == "IDAT") {
            compressed = data;
        } else {
            CHECK(data.empty());
        }
        remaining = remaining.subspan(12 + size);
    }
    CHECK(remaining.empty());

    constexpr int dim = 46;
    std::vector<std::uint8_t> scanlines((dim + 1) * dim);
    uLongf decodedSize = static_cast<uLongf>(scanlines.size());
    REQUIRE(uncompress(scanlines.data(), &decodedSize, compressed.data(),
                       static_cast<uLong>(compressed.size())) == Z_OK);
    REQUIRE(decodedSize == scanlines.size());
    std::size_t mismatches = 0;
    for (int y = 0; y < dim; ++y) {
        const auto offset = static_cast<std::size_t>(y * (dim + 1));
        CHECK(scanlines[offset] == 0); // No scanline filter.
        for (int x = 0; x < dim; ++x) {
            const bool dark = qr->module(x / 2 - 1, y / 2 - 1);
            if (scanlines[offset + 1 + static_cast<std::size_t>(x)] != (dark ? 0x00 : 0xff)) {
                ++mismatches;
            }
        }
    }
    CHECK(mismatches == 0);
}
