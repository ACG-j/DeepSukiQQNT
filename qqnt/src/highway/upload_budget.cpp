module;
#include <trantor/net/EventLoop.h>
#include <trantor/net/InetAddress.h>
#include <trantor/net/TcpClient.h>
#include <trantor/net/Resolver.h>

#include <openssl/crypto.h>

module deepsuki.qqnt.highway.upload_budget;
import std;
import deepsuki.qqnt.highway.frame;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_proxy;
import deepsuki.qqnt.net.http_response_reader;

namespace deepsuki::qqnt::highway {
namespace {

struct UploadJob : std::enable_shared_from_this<UploadJob> {
    trantor::EventLoop* loop{nullptr};
    net::ParsedEndpointUrl endpoint;
    net::HttpProxy proxy;
    std::vector<std::vector<std::uint8_t>> frames;
    std::function<void(std::expected<void, std::string>)> callback;
    std::size_t index{0};
    std::shared_ptr<trantor::TcpClient> client;
    std::shared_ptr<trantor::Resolver> resolver;
    static constexpr std::size_t maxResponse = 8U * 1024U * 1024U;
    net::detail::HttpResponseReader reader{maxResponse};
    net::detail::HttpProxyHandshake proxyHandshake;
    bool proxyHandshakePending{false};
    using Clock = std::chrono::steady_clock;
    detail::UploadBudget budget;
    Clock::time_point deadline{};
    Clock::time_point frameDeadline{};
    trantor::TimerId timer{0};
    bool settled{false};

    void cancelTimer() {
        if (timer != 0) loop->invalidateTimer(std::exchange(timer, 0));
    }

    // Every posted frame has its own generation: an old close, timer, DNS
    // result or TCP callback must not terminate a subsequent exchange.
    bool active(std::size_t generation) const {
        return !settled && index == generation;
    }

    static void releaseFrame(std::vector<std::uint8_t>& frame) {
        if (!frame.empty()) OPENSSL_cleanse(frame.data(), frame.size());
        std::vector<std::uint8_t>{}.swap(frame);
    }

    void finish(std::expected<void, std::string> result) {
        if (settled) return;
        settled = true;
        cancelTimer();
        for (auto& frame : frames) releaseFrame(frame);
        frames.clear();
        if (client) {
            client->disconnect();
            client.reset();
        }
        resolver.reset();
        if (callback) {
            auto cb = std::move(callback);
            callback = nullptr;
            cb(std::move(result));
        }
    }

    void fail(std::string message) {
        finish(std::unexpected(std::move(message)));
    }

    void acceptBody(std::span<const std::uint8_t> body) {
        auto decoded = decodeHighwayFrame(body);
        if (!decoded.has_value()) {
            finish(std::unexpected(decoded.error()));
            return;
        }
        if (decoded->errorCode != 0) {
            finish(std::unexpected(
                "Highway block rejected with error " + std::to_string(decoded->errorCode)));
            return;
        }
        if (decoded->hasSegRet && decoded->segRet != 0) {
            finish(std::unexpected(
                "Highway segment rejected with retcode " + std::to_string(decoded->segRet)));
            return;
        }
        cancelTimer();
        releaseFrame(frames[index]);
        ++index;
        client.reset();
        resolver.reset();
        loop->queueInLoop([self = shared_from_this()] { self->postCurrent(); });
    }

    void sendPostRequest(const trantor::TcpConnectionPtr& conn, std::size_t generation) {
        if (Clock::now() >= frameDeadline) {
            fail("Highway upload timed out");
            return;
        }
        std::string path = endpoint.path.empty() ? "/" : endpoint.path;
        std::ostringstream req;
        req << "POST " << path << " HTTP/1.1\r\n";
        req << "Host: " << endpoint.host << "\r\n";
        req << "User-Agent: Mozilla/5.0 (compatible; MSIE 10.0; Windows NT 6.2)\r\n";
        req << "Accept-Encoding: identity\r\n";
        req << "Content-Length: " << frames[generation].size() << "\r\n";
        req << "Connection: close\r\n\r\n";
        conn->send(req.str());
        // A write error can synchronously close the connection.
        if (active(generation) && conn->connected()) {
            const auto& frame = frames[generation];
            if (!frame.empty()) conn->send(frame.data(), frame.size());
        }
    }

    void feedResponseBytes(std::string_view bytes, bool eof) {
        auto result = reader.feed(bytes, eof);
        if (Clock::now() >= frameDeadline) {
            fail("Highway upload timed out");
        } else if (!result) {
            fail("Highway: " + result.error());
        } else if (*result) {
            const auto& response = **result;
            if (response.status < 200 || response.status >= 300) {
                fail("Highway HTTP status " + std::to_string(response.status));
                return;
            }
            acceptBody({reinterpret_cast<const std::uint8_t*>(response.body.data()), response.body.size()});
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
                fail("Highway upload timed out");
                return;
            }
            if (!result) {
                fail("Highway: " + result.error());
                return;
            }
            if (!*result) {
                return;
            }
            proxyHandshakePending = false;
            if (!conn || !conn->connected()) {
                fail("Highway proxy closed tunnel before upload");
                return;
            }
            sendPostRequest(conn, generation);
            if (!active(generation) || (**result).empty()) {
                return;
            }
            feedResponseBytes(**result, false);
            return;
        }
        feedResponseBytes(owned, !msg);
    }

    void connectResolved(const trantor::InetAddress& address) {
        auto self = shared_from_this();
        client = std::make_shared<trantor::TcpClient>(loop, address, "HighwayUpload");
        client->setConnectionCallback([self, generation = index](const trantor::TcpConnectionPtr& conn) {
            if (!self->active(generation)) {
                if (conn && conn->connected()) {
                    conn->forceClose();
                }
                return;
            }
            if (!conn || !conn->connected()) {
                self->onBytes(conn, nullptr, generation);
                return;
            }
            if (self->proxy.enabled()) {
                const std::uint16_t targetPort = self->endpoint.port == 0 ? 80 : self->endpoint.port;
                auto req = net::detail::buildConnectRequest(self->endpoint.host, targetPort);
                if (!req) {
                    self->fail("Highway: " + req.error());
                    return;
                }
                self->proxyHandshakePending = true;
                self->proxyHandshake = {};
                conn->send(*req);
                return;
            }
            self->sendPostRequest(conn, generation);
        });
        client->setConnectionErrorCallback([self, generation = index]() {
            if (self->active(generation)) {
                self->fail("Highway TCP connection failed");
            }
        });
        client->setMessageCallback([self, generation = index](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* msg) {
            if (!self->active(generation)) {
                msg->retrieveAll();
                return;
            }
            self->onBytes(conn, msg, generation);
        });
        client->connect();
    }

    void postCurrent() {
        if (settled) {
            return;
        }
        if (index >= frames.size()) {
            finish({});
            return;
        }
        if (endpoint.scheme == "https") {
            fail("Highway HTTPS upload is not implemented; use the HTTP session URL");
            return;
        }
        const auto now = Clock::now();
        frameDeadline = std::min(deadline, now + budget.frame);
        if (now >= frameDeadline) {
            fail("Highway upload timed out");
            return;
        }
        const std::chrono::duration<double> remaining = frameDeadline - now;
        timer = loop->runAfter(remaining.count(), [weak = weak_from_this(), generation = index] {
            if (auto job = weak.lock(); job && job->active(generation)) job->fail("Highway upload timed out");
        });
        reader = net::detail::HttpResponseReader{maxResponse};
        proxyHandshake = {};
        proxyHandshakePending = false;
        const std::string& dialHost = proxy.enabled() ? proxy.host : endpoint.host;
        const std::uint16_t dialPort = proxy.enabled() ? proxy.port : (endpoint.port == 0 ? 80 : endpoint.port);
        const bool ipv6 = dialHost.find(':') != std::string::npos;
        const trantor::InetAddress numeric(dialHost, dialPort, ipv6);
        if (!numeric.isUnspecified()) {
            connectResolved(numeric);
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
                [self, dialPort, generation = index](const std::vector<trantor::InetAddress>& addresses) {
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
                    self->fail("Highway DNS resolution failed");
                    return;
                }
                self->connectResolved(trantor::InetAddress(selected->toIp(), dialPort, selected->isIpV6()));
            }));
    }
};

} // namespace

void detail::uploadWithBudget(
    trantor::EventLoop* loop,
    const net::ParsedEndpointUrl& endpoint,
    std::vector<std::vector<std::uint8_t>> frames,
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
    job->frames = std::move(frames);
    job->callback = std::move(callback);
    loop->runInLoop([job] { job->postCurrent(); });
}

} // namespace deepsuki::qqnt::highway
