module;
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

export module deepsuki.qqnt.net.http;

export namespace deepsuki::qqnt::net {

inline constexpr std::string_view kDefaultUserAgent =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
    "(KHTML, like Gecko) QQ/9.9.38-55398 Chrome/131.0.0.0 Electron/33.2.0 Safari/537.36";

struct AsyncHttpResponse {
    int status{0};
    std::string body;
    std::string location;
    std::string contentDisposition;
    bool keepAlive{false};
    bool explicitKeepAlive{false};
};

struct ParsedEndpointUrl {
    std::string scheme;
    std::string host;
    uint16_t port{80};
    std::string path{"/"};
};

struct HttpProxy {
    std::string host;
    uint16_t port{0};

    [[nodiscard]] bool enabled() const noexcept { return !host.empty() && port != 0; }
};

[[nodiscard]] std::string toLowerAscii(std::string_view sv);
[[nodiscard]] std::string trimAscii(std::string_view sv);
[[nodiscard]] std::string urlDecode(std::string_view in);
[[nodiscard]] std::string base64Encode(std::span<const uint8_t> data);
[[nodiscard]] std::optional<ParsedEndpointUrl> parseSimpleUrl(std::string_view url);
[[nodiscard]] std::unordered_map<std::string, std::string> parseFormOrQuery(std::string_view raw);

}  // namespace deepsuki::qqnt::net
