module;
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

export module deepsuki.qqnt.net.http_proxy;

export namespace deepsuki::qqnt::net::detail {

// Validates a target authority and formats an HTTP/1.1 CONNECT request.
[[nodiscard]] inline std::expected<std::string, std::string> buildConnectRequest(
    std::string_view targetHost,
    std::uint16_t targetPort) {
    if (targetHost.empty() || targetPort == 0 ||
        targetHost.find_first_of("\r\n \t/?#&@") != std::string_view::npos) {
        return std::unexpected(std::string("proxy CONNECT target is invalid"));
    }
    std::string authority;
    if (targetHost.find(':') != std::string_view::npos && !targetHost.starts_with('[')) {
        authority.reserve(targetHost.size() + 8);
        authority.push_back('[');
        authority.append(targetHost);
        authority.push_back(']');
    } else {
        authority.assign(targetHost);
    }
    authority.push_back(':');
    authority.append(std::to_string(targetPort));
    return "CONNECT " + authority + " HTTP/1.1\r\nHost: " + authority + "\r\n\r\n";
}

// Consumes one HTTP CONNECT response header block. Returns empty optional while
// waiting for more bytes, leftover bytes after "\r\n\r\n" once accepted, or an
// error if the proxy rejected or sent an oversized/malformed response.
class HttpProxyHandshake {
public:
    static constexpr std::size_t kMaxHeaderBytes = 16U * 1024U;

    [[nodiscard]] std::expected<std::optional<std::string>, std::string> feed(
        std::string_view bytes,
        bool eof = false) {
        if (bytes.size() > kMaxHeaderBytes - buffer_.size()) {
            const auto remaining = kMaxHeaderBytes - buffer_.size();
            const auto probeEnd = bytes.substr(0, remaining + 4).find("\r\n\r\n");
            if (probeEnd == std::string_view::npos) {
                return std::unexpected(std::string("proxy response headers too large"));
            }
        }
        buffer_.append(bytes);
        const auto headerEnd = buffer_.find("\r\n\r\n");
        if (headerEnd == std::string::npos) {
            if (buffer_.size() > kMaxHeaderBytes) {
                return std::unexpected(std::string("proxy response headers too large"));
            }
            if (eof) {
                return std::unexpected(std::string("proxy closed connection before CONNECT response"));
            }
            return std::nullopt;
        }
        if (headerEnd > kMaxHeaderBytes) {
            return std::unexpected(std::string("proxy response headers too large"));
        }
        const auto statusLine = std::string_view(buffer_).substr(0, buffer_.find("\r\n"));
        if (!(statusLine.starts_with("HTTP/1.0 200 ") ||
              statusLine.starts_with("HTTP/1.1 200 ") ||
              statusLine == "HTTP/1.0 200" ||
              statusLine == "HTTP/1.1 200")) {
            return std::unexpected("proxy CONNECT rejected: " + std::string(statusLine));
        }
        std::string leftover = buffer_.substr(headerEnd + 4);
        buffer_.clear();
        return leftover;
    }

private:
    std::string buffer_;
};

} // namespace deepsuki::qqnt::net::detail
