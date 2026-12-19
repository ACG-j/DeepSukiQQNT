#ifdef DEEPSUKI_QQNT_MODULES
module;
#else
#include "deepsuki/qqnt/net/http.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#endif
#include <cstdlib>
#include <cstdint>
#include <openssl/evp.h>

#ifdef DEEPSUKI_QQNT_MODULES
module deepsuki.qqnt.net.http;
import std;
#endif

namespace deepsuki::qqnt::net {

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string trimAscii(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return std::string(sv);
}

std::string urlDecode(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '+') {
            out.push_back(' ');
        } else if (in[i] == '%' && i + 2 < in.size()) {
            auto hexVal = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            const int hi = hexVal(in[i + 1]);
            const int lo = hexVal(in[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
            out.push_back(in[i]);
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::string base64Encode(std::span<const uint8_t> data) {
    if (data.empty()) {
        return {};
    }
    std::string out(((data.size() + 2) / 3) * 4, '\0');
    const int written = EVP_EncodeBlock(
        reinterpret_cast<unsigned char*>(out.data()),
        data.data(),
        static_cast<int>(data.size()));
    if (written < 0) {
        return {};
    }
    out.resize(static_cast<size_t>(written));
    return out;
}

std::optional<ParsedEndpointUrl> parseSimpleUrl(std::string_view url) {
    const size_t schemePos = url.find("://");
    if (schemePos == std::string_view::npos) {
        return std::nullopt;
    }
    ParsedEndpointUrl out;
    out.scheme = toLowerAscii(url.substr(0, schemePos));
    const std::string_view rest = url.substr(schemePos + 3);
    const size_t suffixPos = rest.find_first_of("/?#");
    const std::string_view hostPort = rest.substr(0, suffixPos);
    if (hostPort.find('@') != std::string_view::npos || url.find_first_of("\r\n \t#") != std::string_view::npos)
        return std::nullopt;
    if (suffixPos != std::string_view::npos)
        out.path = rest[suffixPos] == '?' ? "/" + std::string(rest.substr(suffixPos)) : std::string(rest.substr(suffixPos));

    std::string_view portSv;
    if (!hostPort.empty() && hostPort.front() == '[') {
        const auto end = hostPort.find(']');
        if (end == std::string_view::npos || end == 1) return std::nullopt;
        out.host = std::string(hostPort.substr(1, end - 1));
        if (end + 1 < hostPort.size()) {
            if (hostPort[end + 1] != ':') return std::nullopt;
            portSv = hostPort.substr(end + 2);
            if (portSv.empty()) return std::nullopt;
        }
    } else {
        const auto colon = hostPort.find(':');
        if (colon != std::string_view::npos) {
            if (hostPort.find(':', colon + 1) != std::string_view::npos) return std::nullopt;
            out.host = std::string(hostPort.substr(0, colon));
            portSv = hostPort.substr(colon + 1);
            if (portSv.empty()) return std::nullopt;
        } else out.host = std::string(hostPort);
    }
    if (!portSv.empty()) {
        uint16_t p = 0;
        auto [ptr, ec] = std::from_chars(portSv.data(), portSv.data() + portSv.size(), p);
        if (ec != std::errc{} || ptr != portSv.data() + portSv.size() || p == 0) {
            return std::nullopt;
        }
        out.port = p;
    } else {
        out.port = (out.scheme == "https" || out.scheme == "wss") ? 443 : 80;
    }
    if (out.host.empty()) {
        return std::nullopt;
    }
    return out;
}

std::unordered_map<std::string, std::string> parseFormOrQuery(std::string_view raw) {
    std::unordered_map<std::string, std::string> out;
    size_t pos = 0;
    while (pos < raw.size()) {
        const size_t amp = raw.find('&', pos);
        const std::string_view pair =
            (amp == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, amp - pos);
        if (!pair.empty()) {
            const size_t eq = pair.find('=');
            if (eq == std::string_view::npos) {
                out[urlDecode(pair)] = "";
            } else {
                out[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
            }
        }
        if (amp == std::string_view::npos) {
            break;
        }
        pos = amp + 1;
    }
    return out;
}

}  // namespace deepsuki::qqnt::net
