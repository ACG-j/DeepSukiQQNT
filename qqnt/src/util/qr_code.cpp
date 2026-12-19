#ifdef DEEPSUKI_QQNT_MODULES
module deepsuki.qqnt.util.qr_code;
import std;
#else
#include "deepsuki/qqnt/util/qr_code.hpp"
#endif

namespace deepsuki::qqnt::util {

std::expected<QrCode, std::string> QrCode::encodeText(std::string_view text) {
    auto codewords = qr_detail::encodeCodewords(text);
    if (!codewords.has_value()) {
        return std::unexpected(codewords.error());
    }

    QrCode qr;
    qr.version_ = codewords->version;
    qr.size_ = codewords->version * 4 + 17;
    qr.modules_ = qr_detail::buildMatrix(codewords->version, codewords->bytes);
    return qr;
}

bool QrCode::module(int x, int y) const noexcept {
    return qr_detail::MatrixView{size_, modules_}.module(x, y);
}

std::string QrCode::renderTerminal(TerminalQrStyle style, int quietZone) const {
    return qr_detail::renderTerminal({size_, modules_}, style, quietZone);
}

std::expected<std::vector<std::uint8_t>, std::string> QrCode::encodePng(
    int scale,
    int quietZone) const {
    return qr_detail::encodePng({size_, modules_}, scale, quietZone);
}

}  // namespace deepsuki::qqnt::util
