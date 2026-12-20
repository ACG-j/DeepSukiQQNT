module;
#include <trantor/net/EventLoop.h>
#include <trantor/net/InetAddress.h>
#include <trantor/net/Resolver.h>
#include <trantor/net/TcpClient.h>
#include <trantor/net/TLSPolicy.h>

module deepsuki.qqnt.net.async_http;
import std;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_proxy;
import deepsuki.qqnt.net.http_response_reader;

namespace deepsuki::qqnt::net {
namespace {

struct HttpJob : std::enable_shared_from_this<HttpJob> {
    trantor::EventLoop* loop{nullptr};
    std::string method;
    ParsedEndpointUrl endpoint;
    HttpProxy proxy;
    std::unordered_map<std::string, std::string> headers;
    std::string requestBody;
    detail::HttpResponseReader reader;
    detail::HttpProxyHandshake proxyHandshake;
    bool proxyHandshakePending{false};
    bool requestSent{false};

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

    void feedResponseBytes(std::string_view bytes, bool eof) {
        if (settled) {
            return;
        }
        auto result = reader.feed(bytes, eof);
        if (!result) finish(std::unexpected(std::move(result.error())));
        else if (*result) finish(std::move(**result));
    }

    void sendRequest(const trantor::TcpConnectionPtr& conn) {
        if (settled || requestSent || !conn || !conn->connected()) {
            return;
        }
        requestSent = true;
        std::ostringstream req;
        const std::string path = endpoint.path.empty() ? "/" : endpoint.path;
        req << method << " " << path << " HTTP/1.1\r\n";
        const auto host = endpoint.host.find(':') == std::string::npos
            ? endpoint.host : "[" + endpoint.host + "]";
        req << "Host: " << host << ":" << endpoint.port << "\r\n";
        req << "Connection: close\r\n";
        req << "Accept-Encoding: identity\r\n";
        bool hasLengthHeader = false;
        for (const auto& [name, value] : headers) {
            if (toLowerAscii(name) == "content-length") {
                hasLengthHeader = true;
            }
            req << name << ": " << value << "\r\n";
        }
        if (!hasLengthHeader) {
            req << "Content-Length: " << requestBody.size() << "\r\n";
        }
        req << "\r\n";
        conn->send(req.str());
        if (!settled && conn->connected() && !requestBody.empty()) {
            conn->send(requestBody);
        }
    }

    void onBytes(const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* msg) {
        if (settled) {
            if (msg) msg->retrieveAll();
            return;
        }
        std::string owned;
        if (msg) {
            owned.assign(msg->peek(), msg->readableBytes());
            msg->retrieveAll();
        }
        if (proxyHandshakePending) {
            auto result = proxyHandshake.feed(owned, !msg);
            if (!result) {
                finish(std::unexpected("HTTP: " + result.error()));
                return;
            }
            if (!*result) {
                return;
            }
            proxyHandshakePending = false;
            if (!conn || !conn->connected()) {
                finish(std::unexpected(std::string("HTTP proxy closed tunnel before request")));
                return;
            }
            if (endpoint.scheme == "https") {
                if (!(**result).empty()) {
                    finish(std::unexpected(std::string("HTTP proxy sent unexpected bytes before TLS handshake")));
                    return;
                }
                auto self = shared_from_this();
                conn->startEncryption(
                    trantor::TLSPolicy::defaultClientPolicy(endpoint.host),
                    false,
                    [self](const trantor::TcpConnectionPtr& upgraded) {
                        if (self->settled) {
                            return;
                        }
                        if (!upgraded || !upgraded->connected()) {
                            self->finish(std::unexpected(std::string("HTTP TLS handshake over proxy failed")));
                            return;
                        }
                        self->sendRequest(upgraded);
                    });
                return;
            }
            sendRequest(conn);
            if (!settled && !(**result).empty()) {
                feedResponseBytes(**result, false);
            }
            return;
        }
        feedResponseBytes(owned, !msg);
    }

    void connectTo(const trantor::InetAddress& address) {
        auto self = shared_from_this();
        client = std::make_shared<trantor::TcpClient>(loop, address, "AsyncHttp");
        if (endpoint.scheme == "https" && !proxy.enabled()) {
            client->enableSSL(trantor::TLSPolicy::defaultClientPolicy(endpoint.host));
        }
        client->setConnectionCallback([self](const trantor::TcpConnectionPtr& conn) {
            if (self->settled) {
                return;
            }
            if (!conn || !conn->connected()) {
                self->onBytes(conn, nullptr);
                return;
            }
            if (self->proxy.enabled() && !self->requestSent && !self->proxyHandshakePending) {
                auto req = detail::buildConnectRequest(self->endpoint.host, self->endpoint.port);
                if (!req) {
                    self->finish(std::unexpected("HTTP: " + req.error()));
                    return;
                }
                self->proxyHandshakePending = true;
                self->proxyHandshake = {};
                conn->send(*req);
                return;
            }
            self->sendRequest(conn);
        });
        client->setConnectionErrorCallback([self]() {
            if (!self->settled) {
                self->finish(std::unexpected(std::string("HTTP connection failed")));
            }
        });
        client->setMessageCallback([self](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* msg) {
            self->onBytes(conn, msg);
        });
        client->connect();
    }

    void start() {
        const std::uint16_t port = endpoint.port == 0 ? (endpoint.scheme == "https" ? 443 : 80) : endpoint.port;
        endpoint.port = port;
        const std::string& dialHost = proxy.enabled() ? proxy.host : endpoint.host;
        const std::uint16_t dialPort = proxy.enabled() ? proxy.port : port;
        const bool ipv6 = dialHost.find(':') != std::string::npos;
        const trantor::InetAddress numeric(dialHost, dialPort, ipv6);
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
            dialHost,
            trantor::Resolver::ResolverResultsCallback([self, dialPort](const std::vector<trantor::InetAddress>& addresses) {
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
                self->connectTo(trantor::InetAddress(selected->toIp(), dialPort, selected->isIpV6()));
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
    std::function<void(std::expected<AsyncHttpResponse, std::string>)> callback,
    HttpProxy proxy) {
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
    job->proxy = std::move(proxy);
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
