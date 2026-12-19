#ifdef DEEPSUKI_QQNT_MODULES
module;
#endif
#include <trantor/net/TcpConnection.h>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#ifdef DEEPSUKI_QQNT_MODULES
export module deepsuki.qqnt.net.http_server;

export
#endif
namespace deepsuki::qqnt::net {

struct HttpRequest {
    std::string method;
    std::string path;
    std::unordered_map<std::string, std::string> query;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
};

[[nodiscard]] std::optional<HttpRequest> tryConsumeHttpRequest(std::string& buf, bool& malformed);

void sendHttpJsonResponse(
    const trantor::TcpConnectionPtr& conn,
    int statusCode,
    std::string_view reason,
    std::string_view jsonBody,
    bool closeConnection = true);

// Returns true if authorized; otherwise sets outHttpStatus to 401 (missing) or 403 (mismatch).
[[nodiscard]] bool checkBearerOrQueryToken(
    const HttpRequest& req,
    std::string_view expectedToken,
    int& outHttpStatus);

}  // namespace deepsuki::qqnt::net
