module deepsuki.qqnt.cli.probe;

import std;
import :frame_inspection;
import deepsuki.qqnt.crypto.tea;

namespace deepsuki::qqnt::cli::probe {

std::string toHex(std::span<const std::uint8_t> data) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(data.size() * 2);
    for (const std::uint8_t b : data) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

std::optional<ParsedReply> decodeReply(
    std::span<const std::uint8_t> frame,
    const std::vector<std::pair<std::string, std::array<std::uint8_t, 16>>>& keys) {
    auto svc = codec::parseServiceFrame(frame);
    if (!svc) {
        return std::nullopt;
    }
    for (const auto& [name, key] : keys) {
        std::vector<std::uint8_t> plain;
        if (svc->encrypt == codec::EncryptType::None) {
            plain = svc->cipher;
        } else {
            plain = crypto::teaDecrypt(svc->cipher, key);
        }
        if (plain.empty()) {
            continue;
        }
        auto sso = codec::parseSsoResponse(plain);
        if (!sso) {
            continue;
        }
        ParsedReply out;
        out.service = *svc;
        out.sso = std::move(*sso);
        out.keyName = svc->encrypt == codec::EncryptType::None ? "none" : name;
        return out;
    }
    return std::nullopt;
}

} // namespace deepsuki::qqnt::cli::probe
