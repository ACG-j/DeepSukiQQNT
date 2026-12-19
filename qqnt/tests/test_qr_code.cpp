#include <catch2/catch_test_macros.hpp>
#include <string>

import deepsuki.qqnt.util.qr_code;

namespace util = deepsuki::qqnt::util;

TEST_CASE("QrCode encodes URLs into ISO matrix, terminal half-blocks, and PNG bytes") {
    const std::string shortUrl = "https://ssl.ptlogin2.qq.com/jump?u1=https%3A%2F%2Fqzone.qq.com&daid=5";
    auto qr = util::QrCode::encodeText(shortUrl);
    REQUIRE(qr.has_value());
    CHECK(qr->version() >= 1);
    CHECK(qr->size() == qr->version() * 4 + 17);

    // Top-left finder corners + separators + dark module invariants.
    CHECK(qr->module(0, 0));
    CHECK(qr->module(3, 3));
    CHECK(qr->module(6, 6));
    CHECK_FALSE(qr->module(1, 1));
    CHECK_FALSE(qr->module(7, 7));
    CHECK(qr->module(8, qr->size() - 8));

    const std::string ascii = qr->renderTerminal(util::TerminalQrStyle::AsciiCompat, 1);
    const std::string ansi = qr->renderTerminal(util::TerminalQrStyle::ColorHalfBlock, 1);
    CHECK(ascii.find('#') != std::string::npos);
    CHECK(ansi.find("\x1b[40m") != std::string::npos);

    auto png = qr->encodePng(4, 2);
    REQUIRE(png.has_value());
    REQUIRE(png->size() > 32);
    CHECK((*png)[0] == 0x89);
    CHECK((*png)[1] == 'P');
    CHECK((*png)[2] == 'N');
    CHECK((*png)[3] == 'G');

    // Longer URL exercises version >= 7 with version info and multi-block RS interleaving.
    const std::string longUrl(180, 'A');
    auto bigQr = util::QrCode::encodeText(longUrl);
    REQUIRE(bigQr.has_value());
    CHECK(bigQr->version() >= 7);
    CHECK(bigQr->size() == bigQr->version() * 4 + 17);
}
