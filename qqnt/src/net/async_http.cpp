#ifdef DEEPSUKI_QQNT_MODULES
module;
#else
#include "deepsuki/qqnt/net/async_http.hpp"
#include "deepsuki/qqnt/net/http.hpp"
#include "http_response_reader.hpp"
#include <memory>
#include <sstream>
#include <utility>
#endif
#include <trantor/net/EventLoop.h>
#include <trantor/net/InetAddress.h>
#include <trantor/net/Resolver.h>
#include <trantor/net/TcpClient.h>
#include <trantor/net/TLSPolicy.h>

#ifdef DEEPSUKI_QQNT_MODULES
module deepsuki.qqnt.net.async_http;
import std;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_response_reader;
#endif

namespace deepsuki::qqnt::net {
namespace {

struct HttpJob : std::enable_shared_from_this<HttpJob> {
    trantor::EventLoop* loop{nullptr};
    std::string method;
    ParsedEndpointUrl endpoint;
    std::unordered_map<std::string, std::string> headers;
    std::string requestBody;
    detail::HttpResponseReader reader;

    std::function<void(std::expected<AsyncHttpResponse, std::string>)> callback;
    std::shared_ptr<trantor::TcpClient> client;
    std::shared_ptr<trantor::Resolver> resolver;
    bool settled{false};
    trantor::TimerId timeoutTimer{0};

    HttpJob(std::size_t limit, bool head) : reader(limit, head) {}

    void finish(std::expected<AsyncHttpResponse, std::string> result) {
        if (settled) {
            return;
        }
        settled = true;
        if (timeoutTimer != 0) {
            loop->invalidateTimer(timeoutTimer);
            timeoutTimer = 0;
        }
        client.reset();
        resolver.reset();
        if (callback) {
            auto cb = std::move(callback);
            callback = nullptr;
            cb(std::move(result));
        }
    }

    void onBytes(trantor::MsgBuffer* msg) {
        if (settled) {
            if (msg) msg->retrieveAll();
            return;
        }
        const auto bytes = msg ? std::string_view(msg->peek(), msg->readableBytes()) : std::string_view{};
        auto result = reader.feed(bytes, !msg);
        if (msg) msg->retrieveAll();
        if (!result) finish(std::unexpected(std::move(result.error())));
        else if (*result) finish(std::move(**result));
    }

    void connectTo(const trantor::InetAddress& address) {
        auto self = shared_from_this();
        client = std::make_shared<trantor::TcpClient>(loop, address, "AsyncHttp");
        if (endpoint.scheme == "https") {
            client->enableSSL(trantor::TLSPolicy::defaultClientPolicy(endpoint.host));
        }
        client->setConnectionCallback([self](const trantor::TcpConnectionPtr& conn) {
            if (self->settled) {
                return;
            }
            if (!conn || !conn->connected()) {
                self->onBytes(nullptr);
                return;
            }
            std::ostringstream req;
            const std::string path = self->endpoint.path.empty() ? "/" : self->endpoint.path;
            req << self->method << " " << path << " HTTP/1.1\r\n";
            const auto host = self->endpoint.host.find(':') == std::string::npos
                ? self->endpoint.host : "[" + self->endpoint.host + "]";
            req << "Host: " << host << ":" << self->endpoint.port << "\r\n";
            req << "Connection: close\r\n";
            req << "Accept-Encoding: identity\r\n";
            bool hasLengthHeader = false;
            for (const auto& [name, value] : self->headers) {
                if (toLowerAscii(name) == "content-length") {
                    hasLengthHeader = true;
                }
                req << name << ": " << value << "\r\n";
            }
            if (!hasLengthHeader) {
                req << "Content-Length: " << self->requestBody.size() << "\r\n";
            }
            req << "\r\n";
            conn->send(req.str());
            if (!self->settled && conn->connected() && !self->requestBody.empty()) {
                conn->send(self->requestBody);
            }
        });
        client->setConnectionErrorCallback([self]() {
            if (!self->settled) {
                self->finish(std::unexpected(std::string("HTTP connection failed")));
            }
        });
        client->setMessageCallback([self](const trantor::TcpConnectionPtr&, trantor::MsgBuffer* msg) {
            self->onBytes(msg);
        });
        client->connect();
    }

    void start() {
        const std::uint16_t port = endpoint.port == 0 ? (endpoint.scheme == "https" ? 443 : 80) : endpoint.port;
        endpoint.port = port;
        const bool ipv6 = endpoint.host.find(':') != std::string::npos;
        const trantor::InetAddress numeric(endpoint.host, port, ipv6);
        if (!numeric.isUnspecified()) {
            connectTo(numeric);
            return;
        }
        resolver = trantor::Resolver::newResolver(loop, 10);
        if (!resolver) {
            finish(std::unexpected(std::string("HTTP DNS resolver is unavailable")));
            return;
        }
        auto self = shared_from_this();
        resolver->resolve(
            endpoint.host,
            trantor::Resolver::ResolverResultsCallback([self, port](const std::vector<trantor::InetAddress>& addresses) {
                if (self->settled) {
                    return;
                }
                const trantor::InetAddress* selected = nullptr;
                for (const auto& address : addresses) {
                    const auto ip = address.toIp();
                    if (address.isUnspecified() || ip.empty() || ip == "0.0.0.0" ||
                        ip == "::" || ip == "0:0:0:0:0:0:0:0") {
                        continue;
                    }
                    if (selected == nullptr || !address.isIpV6()) {
                        selected = &address;
                        if (!address.isIpV6()) {
                            break;
                        }
                    }
                }
                if (selected == nullptr) {
                    self->finish(std::unexpected(std::string("HTTP DNS resolution failed")));
                    return;
                }
                self->connectTo(trantor::InetAddress(selected->toIp(), port, selected->isIpV6()));
            }));
    }
};

} // namespace

void asyncHttp(
    trantor::EventLoop* loop,
    std::string method,
    std::string url,
    std::unordered_map<std::string, std::string> headers,
    std::string body,
    std::size_t maxBodyBytes,
    std::function<void(std::expected<AsyncHttpResponse, std::string>)> callback) {
    if (loop == nullptr) {
        if (callback) {
            callback(std::unexpected(std::string("HTTP request requires an EventLoop")));
        }
        return;
    }
    auto endpoint = parseSimpleUrl(url);
    if (!endpoint.has_value() || (endpoint->scheme != "http" && endpoint->scheme != "https")) {
        if (callback) {
            callback(std::unexpected(std::string("HTTP URL must be http or https")));
        }
        return;
    }
    auto job = std::make_shared<HttpJob>(maxBodyBytes == 0 ? (8U * 1024U * 1024U) : maxBodyBytes, method == "HEAD");
    job->loop = loop;
    job->method = std::move(method);
    job->endpoint = std::move(*endpoint);
    job->headers = std::move(headers);
    job->requestBody = std::move(body);
    job->callback = std::move(callback);
    loop->runInLoop([job] {
        job->timeoutTimer = job->loop->runAfter(15.0, [weak = job->weak_from_this()] {
            if (auto active = weak.lock()) active->finish(std::unexpected(std::string("HTTP request timed out")));
        });
        job->start();
    });
}

} // namespace deepsuki::qqnt::net
