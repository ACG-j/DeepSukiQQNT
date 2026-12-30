module;

module deepsuki.qqnt.highway.upload_budget;
import std;
import deepsuki.qqnt.highway.frame;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_proxy;
import deepsuki.qqnt.net.http_response_reader;

import mcpplibs.mwrap.trantor;
import mcpplibs.mwrap.openssl;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::highway {
namespace {

struct UploadJob : std::enable_shared_from_this<UploadJob> {
    trantor::EventLoop* loop{nullptr};
    net::ParsedEndpointUrl endpoint;
    net::HttpProxy proxy;
    std::size_t frameCount{0};
    detail::FrameProvider frameProvider;
    std::vector<std::uint8_t> currentFrame;
    std::function<void(std::expected<void, std::string>)> callback;
    std::size_t index{0};
    std::size_t retriesUsed{0};
    std::size_t attemptGen{0};
    std::shared_ptr<trantor::TcpClient> client;
    trantor::TcpConnectionPtr activeConn;
    std::shared_ptr<trantor::Resolver> resolver;
    static constexpr std::size_t maxResponse = 8U * 1024U * 1024U;
    net::detail::HttpResponseReader reader{maxResponse};
    net::detail::HttpProxyHandshake proxyHandshake;
    bool proxyHandshakePending{false};
    bool awaitingResponse{false};
    using Clock = std::chrono::steady_clock;
    detail::UploadBudget budget;
    Clock::time_point deadline{};
    Clock::time_point frameDeadline{};
    trantor::TimerId timer{0};
    bool settled{false};

    void cancelTimer() {
        if (timer != 0) loop->invalidateTimer(std::exchange(timer, 0));
    }

    // Every posted attempt has its own generation: an old close, timer, DNS
    // result or TCP callback must not terminate a subsequent exchange.
    bool active(std::size_t generation) const {
        return !settled && attemptGen == generation;
    }

    static void releaseFrame(std::vector<std::uint8_t>& frame) {
        if (!frame.empty()) OPENSSL_cleanse(frame.data(), frame.size());
        std::vector<std::uint8_t>{}.swap(frame);
    }

    void dropConnection() {
        activeConn.reset();
        if (client) {
            client->disconnect();
            client.reset();
        }
        resolver.reset();
    }

    void finish(std::expected<void, std::string> result) {
        if (settled) return;
        settled = true;
        awaitingResponse = false;
        cancelTimer();
        releaseFrame(currentFrame);
        frameProvider = nullptr;
        dropConnection();
        if (callback) {
            auto cb = std::move(callback);
            callback = nullptr;
            cb(std::move(result));
        }
    }

    void fail(std::string message) {
        finish(std::unexpected(std::move(message)));
    }

    void retryOrFail(std::string message) {
        if (settled) return;
        awaitingResponse = false;
        cancelTimer();
        dropConnection();
        if (retriesUsed < budget.maxChunkRetries && Clock::now() < deadline) {
            ++retriesUsed;
            loop->queueInLoop([self = shared_from_this()] { self->postCurrent(); });
            return;
        }
        fail(std::move(message));
    }

    void acceptBody(std::span<const std::uint8_t> body, bool keepAlive, const trantor::TcpConnectionPtr& conn) {
        auto decoded = decodeHighwayFrame(body);
        if (!decoded.has_value()) {
            fail(decoded.error());
            return;
        }
        if (decoded->errorCode != 0) {
            fail("Highway block rejected with error " + std::to_string(decoded->errorCode));
            return;
        }
        if (decoded->hasSegRet && decoded->segRet != 0) {
            fail("Highway segment rejected with retcode " + std::to_string(decoded->segRet));
            return;
        }
        awaitingResponse = false;
        cancelTimer();
        releaseFrame(currentFrame);
        ++index;
        retriesUsed = 0;
        if (keepAlive && conn && conn->connected() && index < frameCount) {
            activeConn = conn;
            resolver.reset();
        } else {
            dropConnection();
        }
        loop->queueInLoop([self = shared_from_this()] { self->postCurrent(); });
    }

    void sendPostRequest(const trantor::TcpConnectionPtr& conn, std::size_t generation) {
        if (Clock::now() >= frameDeadline) {
            retryOrFail("Highway upload timed out");
            return;
        }
        awaitingResponse = true;
        std::string path = endpoint.path.empty() ? "/" : endpoint.path;
        std::ostringstream req;
        req << "POST " << path << " HTTP/1.1\r\n";
        req << "Host: " << endpoint.host << "\r\n";
        req << "User-Agent: Mozilla/5.0 (compatible; MSIE 10.0; Windows NT 6.2)\r\n";
        req << "Accept-Encoding: identity\r\n";
        req << "Content-Length: " << currentFrame.size() << "\r\n";
        req << "Connection: keep-alive\r\n\r\n";
        conn->send(req.str());
        // A write error can synchronously close the connection.
        if (active(generation) && conn->connected()) {
            if (!currentFrame.empty()) conn->send(currentFrame.data(), currentFrame.size());
        }
    }

    void feedResponseBytes(std::string_view bytes, bool eof, const trantor::TcpConnectionPtr& conn) {
        auto result = reader.feed(bytes, eof);
        if (Clock::now() >= frameDeadline) {
            retryOrFail("Highway upload timed out");
        } else if (!result) {
            retryOrFail("Highway: " + result.error());
        } else if (*result) {
            const auto& response = **result;
            if (response.status >= 500 && response.status <= 599) {
                retryOrFail("Highway HTTP status " + std::to_string(response.status));
                return;
            }
            if (response.status < 200 || response.status >= 300) {
                fail("Highway HTTP status " + std::to_string(response.status));
                return;
            }
            acceptBody(
                {reinterpret_cast<const std::uint8_t*>(response.body.data()), response.body.size()},
                response.explicitKeepAlive,
                conn);
        }
    }

    void onBytes(const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* msg, std::size_t generation) {
        const auto bytes = msg ? std::string_view(msg->peek(), msg->readableBytes()) : std::string_view{};
        std::string owned;
        if (msg) {
            owned.assign(bytes);
            msg->retrieveAll();
        }
        if (proxyHandshakePending) {
            auto result = proxyHandshake.feed(owned, !msg);
            if (Clock::now() >= frameDeadline) {
                retryOrFail("Highway upload timed out");
                return;
            }
            if (!result) {
                retryOrFail("Highway: " + result.error());
                return;
            }
            if (!*result) {
                return;
            }
            proxyHandshakePending = false;
            if (!conn || !conn->connected()) {
                retryOrFail("Highway proxy closed tunnel before upload");
                return;
            }
            if (endpoint.scheme == "https") {
                auto self = shared_from_this();
                auto extra = **result;
                conn->startEncryption(
                    trantor::TLSPolicy::defaultClientPolicy(endpoint.host),
                    false,
                    [self, generation, extra = std::move(extra)](const trantor::TcpConnectionPtr& upgraded) {
                        if (!self->active(generation)) {
                            return;
                        }
                        if (!upgraded || !upgraded->connected()) {
                            self->retryOrFail("Highway TLS handshake over proxy failed");
                            return;
                        }
                        self->activeConn = upgraded;
                        self->sendPostRequest(upgraded, generation);
                        if (self->active(generation) && !extra.empty()) {
                            self->feedResponseBytes(extra, false, upgraded);
                        }
                    });
                return;
            }
            sendPostRequest(conn, generation);
            if (!active(generation) || (**result).empty()) {
                return;
            }
            feedResponseBytes(**result, false, conn);
            return;
        }
        feedResponseBytes(owned, !msg, conn);
    }

    void connectResolved(const trantor::InetAddress& address, std::size_t generation) {
        auto self = shared_from_this();
        client = std::make_shared<trantor::TcpClient>(loop, address, "HighwayUpload");
        if (endpoint.scheme == "https" && !proxy.enabled()) {
            client->enableSSL(trantor::TLSPolicy::defaultClientPolicy(endpoint.host));
        }
        client->setConnectionCallback([self](const trantor::TcpConnectionPtr& conn) {
            if (self->settled) {
                if (conn && conn->connected()) {
                    conn->forceClose();
                }
                return;
            }
            const auto gen = self->attemptGen;
            if (!conn || !conn->connected()) {
                if (self->awaitingResponse) {
                    self->onBytes(conn, nullptr, gen);
                } else {
                    self->activeConn.reset();
                }
                return;
            }
            self->activeConn = conn;
            if (self->proxy.enabled()) {
                const std::uint16_t defaultPort = self->endpoint.scheme == "https" ? 443 : 80;
                const std::uint16_t targetPort = self->endpoint.port == 0 ? defaultPort : self->endpoint.port;
                auto req = net::detail::buildConnectRequest(self->endpoint.host, targetPort);
                if (!req) {
                    self->fail("Highway: " + req.error());
                    return;
                }
                self->proxyHandshakePending = true;
                self->proxyHandshake = {};
                self->awaitingResponse = true;
                conn->send(*req);
                return;
            }
            self->sendPostRequest(conn, gen);
        });
        client->setConnectionErrorCallback([self]() {
            if (!self->settled && self->awaitingResponse) {
                self->retryOrFail("Highway TCP connection failed");
            } else if (!self->settled) {
                self->retryOrFail("Highway TCP connection failed");
            }
        });
        client->setMessageCallback([self](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* msg) {
            if (self->settled || !self->awaitingResponse) {
                msg->retrieveAll();
                return;
            }
            self->onBytes(conn, msg, self->attemptGen);
        });
        (void)generation;
        client->connect();
    }

    void postCurrent() {
        if (settled) return;
        if (index >= frameCount) {
            finish({});
            return;
        }
        const auto now = Clock::now();
        frameDeadline = std::min(deadline, now + budget.frame);
        if (now >= frameDeadline) {
            fail("Highway upload timed out");
            return;
        }
        if (currentFrame.empty() && frameProvider) {
            currentFrame = frameProvider(index);
        }
        if (currentFrame.empty()) {
            fail("Highway frame read failed");
            return;
        }
        const std::size_t generation = ++attemptGen;
        const std::chrono::duration<double> remaining = frameDeadline - now;
        timer = loop->runAfter(remaining.count(), [weak = weak_from_this(), generation] {
            if (auto job = weak.lock(); job && job->active(generation)) {
                job->retryOrFail("Highway upload timed out");
            }
        });
        reader = net::detail::HttpResponseReader{maxResponse};
        proxyHandshake = {};
        proxyHandshakePending = false;
        awaitingResponse = false;

        if (activeConn && activeConn->connected()) {
            sendPostRequest(activeConn, generation);
            return;
        }
        dropConnection();

        const std::uint16_t defaultPort = endpoint.scheme == "https" ? 443 : 80;
        const std::string& dialHost = proxy.enabled() ? proxy.host : endpoint.host;
        const std::uint16_t dialPort = proxy.enabled() ? proxy.port : (endpoint.port == 0 ? defaultPort : endpoint.port);
        const bool ipv6 = dialHost.find(':') != std::string::npos;
        const trantor::InetAddress numeric(dialHost, dialPort, ipv6);
        if (!numeric.isUnspecified()) {
            connectResolved(numeric, generation);
            return;
        }
        resolver = trantor::Resolver::newResolver(loop, 10);
        if (!resolver) {
            fail("Highway DNS resolver is unavailable");
            return;
        }
        auto self = shared_from_this();
        resolver->resolve(
            dialHost,
            trantor::Resolver::ResolverResultsCallback(
                [self, dialPort, generation](const std::vector<trantor::InetAddress>& addresses) {
                if (!self->active(generation)) {
                    return;
                }
                const trantor::InetAddress* selected = nullptr;
                for (const auto& address : addresses) {
                    if (!address.isUnspecified() && (selected == nullptr || !address.isIpV6())) {
                        selected = &address;
                        if (!address.isIpV6()) {
                            break;
                        }
                    }
                }
                if (selected == nullptr) {
                    self->retryOrFail("Highway DNS resolution failed");
                    return;
                }
                self->connectResolved(trantor::InetAddress(selected->toIp(), dialPort, selected->isIpV6()), generation);
            }));
    }
};

} // namespace

void detail::uploadWithBudget(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::size_t frameCount,
    FrameProvider frameProvider,
    std::function<void(std::expected<void, std::string>)> callback,
    UploadBudget budget,
    net::HttpProxy proxy) {
    if (loop == nullptr) {
        if (callback) {
            callback(std::unexpected(std::string("Highway upload requires an EventLoop")));
        }
        return;
    }
    auto job = std::make_shared<UploadJob>();
    job->budget = budget;
    job->deadline = UploadJob::Clock::now() + budget.total;
    job->loop = loop;
    job->endpoint = endpoint;
    job->proxy = std::move(proxy);
    job->frameCount = frameCount;
    job->frameProvider = std::move(frameProvider);
    job->callback = std::move(callback);
    loop->runInLoop([job] { job->postCurrent(); });
}

void detail::uploadWithBudget(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::vector<std::vector<std::uint8_t>> frames,
    std::function<void(std::expected<void, std::string>)> callback,
    UploadBudget budget,
    net::HttpProxy proxy) {
    const std::size_t count = frames.size();
    auto holder = std::make_shared<std::vector<std::vector<std::uint8_t>>>(std::move(frames));
    uploadWithBudget(
        loop,
        endpoint,
        count,
        [holder](std::size_t index) -> std::vector<std::uint8_t> {
            if (index >= holder->size()) return {};
            return (*holder)[index];
        },
        [holder, callback = std::move(callback)](std::expected<void, std::string> result) mutable {
            for (auto& frame : *holder) {
                if (!frame.empty()) OPENSSL_cleanse(frame.data(), frame.size());
                std::vector<std::uint8_t>{}.swap(frame);
            }
            holder->clear();
            if (callback) callback(std::move(result));
        },
        budget,
        std::move(proxy));
}

} // namespace deepsuki::qqnt::highway
