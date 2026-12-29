module;

module deepsuki.qqnt.net.async_http;
import std;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_proxy;
import deepsuki.qqnt.net.http_response_reader;

import mcpplibs.mwrap.trantor;

namespace deepsuki::qqnt::net {
namespace {

constexpr int kMaxRedirects = 5;

std::string formatHostHeader(const ParsedEndpointUrl& endpoint) {
    const auto host = endpoint.host.find(':') == std::string::npos
        ? endpoint.host : "[" + endpoint.host + "]";
    const std::uint16_t defaultPort = endpoint.scheme == "https" ? 443 : 80;
    if (endpoint.port == 0 || endpoint.port == defaultPort) {
        return host;
    }
    return host + ":" + std::to_string(endpoint.port);
}

bool isRedirectStatus(int status) {
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

std::optional<ParsedEndpointUrl> resolveRedirectUrl(const ParsedEndpointUrl& base, std::string_view location) {
    if (location.empty()) return std::nullopt;
    if (location.starts_with("http://") || location.starts_with("https://")) {
        return parseSimpleUrl(location);
    }
    std::string full = base.scheme + "://" + formatHostHeader(base);
    if (location.starts_with("//")) {
        full = base.scheme + ":" + std::string(location);
    } else if (location.starts_with('/')) {
        full.append(location);
    } else {
        std::string_view basePath = base.path.empty() ? "/" : base.path;
        if (const auto q = basePath.find_first_of("?#"); q != std::string_view::npos) {
            basePath = basePath.substr(0, q);
        }
        const auto slash = basePath.rfind('/');
        if (slash != std::string_view::npos) {
            full.append(basePath.substr(0, slash + 1));
        } else {
            full.push_back('/');
        }
        full.append(location);
    }
    return parseSimpleUrl(full);
}

struct HttpJob : std::enable_shared_from_this<HttpJob> {
    trantor::EventLoop* loop{nullptr};
    std::string method;
    ParsedEndpointUrl endpoint;
    HttpProxy proxy;
    std::unordered_map<std::string, std::string> headers;
    std::string requestBody;
    std::size_t maxBodyBytes{8U * 1024U * 1024U};
    double timeoutSeconds{120.0};
    int redirectsLeft{kMaxRedirects};
    detail::HttpResponseReader reader;
    detail::HttpProxyHandshake proxyHandshake;
    bool proxyHandshakePending{false};
    bool requestSent{false};

    std::function<void(std::expected<AsyncHttpResponse, std::string>)> callback;
    std::shared_ptr<trantor::TcpClient> client;
    std::shared_ptr<trantor::Resolver> resolver;
    bool settled{false};
    trantor::TimerId timeoutTimer{0};

    HttpJob(std::size_t limit, bool head) : maxBodyBytes(limit), reader(limit, head) {}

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

    void followRedirect(ParsedEndpointUrl nextEndpoint, int status) {
        if (redirectsLeft <= 0) {
            finish(std::unexpected(std::string("HTTP too many redirects")));
            return;
        }
        --redirectsLeft;
        client.reset();
        resolver.reset();
        proxyHandshakePending = false;
        proxyHandshake = {};
        requestSent = false;
        endpoint = std::move(nextEndpoint);
        if ((status == 301 || status == 302 || status == 303) && method != "HEAD") {
            method = "GET";
            requestBody.clear();
        }
        reader = detail::HttpResponseReader(maxBodyBytes, method == "HEAD");
        start();
    }

    void feedResponseBytes(std::string_view bytes, bool eof) {
        if (settled) {
            return;
        }
        auto result = reader.feed(bytes, eof);
        if (!result) {
            finish(std::unexpected(std::move(result.error())));
        } else if (*result) {
            if (isRedirectStatus((*result)->status) && !(*result)->location.empty()) {
                auto next = resolveRedirectUrl(endpoint, (*result)->location);
                if (!next.has_value() || (next->scheme != "http" && next->scheme != "https")) {
                    finish(std::unexpected(std::string("HTTP redirect target URL is invalid")));
                    return;
                }
                followRedirect(std::move(*next), (*result)->status);
                return;
            }
            finish(std::move(**result));
        }
    }

    void sendRequest(const trantor::TcpConnectionPtr& conn) {
        if (settled || requestSent || !conn || !conn->connected()) {
            return;
        }
        requestSent = true;
        std::ostringstream req;
        const std::string path = endpoint.path.empty() ? "/" : endpoint.path;
        req << method << " " << path << " HTTP/1.1\r\n";
        req << "Host: " << formatHostHeader(endpoint) << "\r\n";
        req << "Connection: close\r\n";
        req << "Accept-Encoding: identity\r\n";
        bool hasLengthHeader = false;
        bool hasUserAgent = false;
        for (const auto& [name, value] : headers) {
            const auto lower = toLowerAscii(name);
            if (lower == "content-length") {
                hasLengthHeader = true;
            } else if (lower == "user-agent") {
                hasUserAgent = true;
            }
            req << name << ": " << value << "\r\n";
        }
        if (!hasUserAgent) {
            req << "User-Agent: " << kDefaultUserAgent << "\r\n";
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
    HttpProxy proxy,
    double timeoutSeconds) {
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
    job->timeoutSeconds = timeoutSeconds > 0.0 ? timeoutSeconds : 120.0;
    job->callback = std::move(callback);
    loop->runInLoop([job] {
        job->timeoutTimer = job->loop->runAfter(job->timeoutSeconds, [weak = job->weak_from_this()] {
            if (auto active = weak.lock()) active->finish(std::unexpected(std::string("HTTP request timed out")));
        });
        job->start();
    });
}

} // namespace deepsuki::qqnt::net
