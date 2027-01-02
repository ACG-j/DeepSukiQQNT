module deepsuki.qqnt.cli.onebot;

import std;
import :option_values;

namespace deepsuki::qqnt::cli::onebot {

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

std::optional<std::array<std::uint8_t, 16>> parseGuidHex(std::string_view hex) {
    std::string clean;
    clean.reserve(32);
    for (const char c : hex) {
        if (c == '-' || c == ' ') continue;
        clean.push_back(c);
    }
    if (clean.size() != 32) {
        return std::nullopt;
    }
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::array<std::uint8_t, 16> out{};
    for (std::size_t i = 0; i < 16; ++i) {
        const int hi = nibble(clean[i * 2]);
        const int lo = nibble(clean[i * 2 + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        out[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    return out;
}

bool parseHostPort(std::string_view text, std::string& host, std::uint16_t& port) {
    const auto colon = text.rfind(':');
    if (colon == std::string_view::npos || colon == 0 || colon + 1 >= text.size()) {
        return false;
    }
    try {
        const auto p = std::stoul(std::string(text.substr(colon + 1)));
        if (p == 0 || p > 65535) return false;
        host = std::string(text.substr(0, colon));
        port = static_cast<std::uint16_t>(p);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace deepsuki::qqnt::cli::onebot
