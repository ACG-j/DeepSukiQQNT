#ifdef DEEPSUKI_QQNT_MODULES
module;
#else
#include "deepsuki/qqnt/net/http_server.hpp"
#include "deepsuki/qqnt/net/http.hpp"
#include <charconv>
#endif
#include <trantor/net/TcpConnection.h>

#ifdef DEEPSUKI_QQNT_MODULES
module deepsuki.qqnt.net.http_server;
import std;
import deepsuki.qqnt.net.http;
#endif

namespace deepsuki::qqnt::net {
namespace {

constexpr size_t kMaxHttpBodyBytes = 8 * 1024 * 1024;

}  // namespace

std::optional<HttpRequest> tryConsumeHttpRequest(std::string& buf, bool& malformed) {
    malformed = false;
    const size_t headerEnd = buf.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        if (buf.size() > 65536) {
            malformed = true;
        }
        return std::nullopt;
    }

    const std::string_view headView(buf.data(), headerEnd);
    const size_t firstLineEnd = headView.find("\r\n");
    const std::string_view reqLine =
        (firstLineEnd == std::string_view::npos) ? headView : headView.substr(0, firstLineEnd);

    const size_t sp1 = reqLine.find(' ');
    const size_t sp2 = (sp1 == std::string_view::npos) ? std::string_view::npos : reqLine.find(' ', sp1 + 1);
    if (sp1 == std::string_view::npos || sp2 == std::string_view::npos) {
        malformed = true;
        return std::nullopt;
    }

    HttpRequest req;
    req.method = toLowerAscii(reqLine.substr(0, sp1));
    const std::string_view target = reqLine.substr(sp1 + 1, sp2 - sp1 - 1);
    const size_t qPos = target.find('?');
    if (qPos == std::string_view::npos) {
        req.path = std::string(target);
    } else {
        req.path = std::string(target.substr(0, qPos));
        req.query = parseFormOrQuery(target.substr(qPos + 1));
    }

    size_t linePos = (firstLineEnd == std::string_view::npos) ? headView.size() : firstLineEnd + 2;
    while (linePos < headView.size()) {
        const size_t nextEnd = headView.find("\r\n", linePos);
        const std::string_view line =
            (nextEnd == std::string_view::npos)
                ? headView.substr(linePos)
                : headView.substr(linePos, nextEnd - linePos);
        const size_t colon = line.find(':');
        if (colon != std::string_view::npos) {
            req.headers[toLowerAscii(trimAscii(line.substr(0, colon)))] =
                trimAscii(line.substr(colon + 1));
        }
        if (nextEnd == std::string_view::npos) {
            break;
        }
        linePos = nextEnd + 2;
    }

    size_t contentLength = 0;
    if (auto it = req.headers.find("content-length"); it != req.headers.end()) {
        size_t cl = 0;
        const auto& val = it->second;
        auto [ptr, ec] = std::from_chars(val.data(), val.data() + val.size(), cl);
        if (ec != std::errc{} || ptr != val.data() + val.size() || cl > kMaxHttpBodyBytes) {
            malformed = true;
            return std::nullopt;
        }
        contentLength = cl;
    }

    const size_t totalNeeded = headerEnd + 4 + contentLength;
    if (buf.size() < totalNeeded) {
        return std::nullopt;
    }

    req.body = buf.substr(headerEnd + 4, contentLength);
    buf.erase(0, totalNeeded);
    return req;
}

void sendHttpJsonResponse(
    const trantor::TcpConnectionPtr& conn,
    int statusCode,
    std::string_view reason,
    std::string_view jsonBody,
    bool closeConnection) {
    if (!conn || !conn->connected()) {
        return;
    }
    std::string resp =
        "HTTP/1.1 " + std::to_string(statusCode) + " " + std::string(reason) + "\r\n"
        "Content-Type: application/json; charset=utf-8\r\n"
        "Content-Length: " + std::to_string(jsonBody.size()) + "\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Connection: " + std::string(closeConnection ? "close" : "keep-alive") + "\r\n\r\n";
    resp.append(jsonBody);
    conn->send(resp);
    if (closeConnection) {
        conn->shutdown();
    }
}

bool checkBearerOrQueryToken(
    const HttpRequest& req,
    std::string_view expectedToken,
    int& outHttpStatus) {
    if (expectedToken.empty()) {
        return true;
    }
    std::string provided;
    if (auto authIt = req.headers.find("authorization"); authIt != req.headers.end()) {
        const std::string lower = toLowerAscii(authIt->second);
        if (lower.rfind("bearer ", 0) == 0) {
            provided = authIt->second.substr(7);
        } else if (lower.rfind("token ", 0) == 0) {
            provided = authIt->second.substr(6);
        } else {
            provided = authIt->second;
        }
    } else if (auto qIt = req.query.find("access_token"); qIt != req.query.end()) {
        provided = qIt->second;
    }

    if (provided.empty()) {
        outHttpStatus = 401;
        return false;
    }
    if (provided != expectedToken) {
        outHttpStatus = 403;
        return false;
    }
    return true;
}

}  // namespace deepsuki::qqnt::net
