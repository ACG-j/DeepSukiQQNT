module;

module deepsuki.qqnt.msf.msf_client;
import std;
import deepsuki.qqnt.codec.wire;
import deepsuki.qqnt.msf.address_policy;
import deepsuki.qqnt.net.backup_dns;
import deepsuki.qqnt.net.doh_dns;

import mcpplibs.mwrap.trantor;

namespace deepsuki::qqnt::msf {
namespace {

enum class LinkState { Idle, ProxyHandshake, Ready, Closed };

constexpr std::size_t kMaxFrameSize = 16 * 1024 * 1024;
constexpr std::size_t kMaxProxyHeaderSize = 16 * 1024;

} // namespace

struct MsfClient::Impl : std::enable_shared_from_this<MsfClient::Impl> {
    explicit Impl(trantor::EventLoop* loop) : loop(loop) {}

    trantor::EventLoop* loop;
    MsfOptions options;
    std::shared_ptr<trantor::TcpClient> client;
    std::shared_ptr<trantor::Resolver> resolver;
    LinkState state{LinkState::Idle};
    std::string buffer;
    ReadyCallback readyCallback;
    FrameCallback frameCallback;
    ErrorCallback errorCallback;
    bool readyNotified{false};
    bool started{false};
    detail::AddressPlan plan;
    std::size_t nextCandidate{0};
    bool systemDnsPending{false};
    bool usingBackupDns{false};
    std::size_t nextDohEndpoint{0};
    std::string systemDnsFailure;
    std::string backupDnsFailure;
    trantor::TimerId dnsTimer{trantor::InvalidTimerId};

    void tryNextAddress() {
        if (state == LinkState::Closed) return;
        if (nextCandidate == plan.candidates.size()) {
            fail("msf: connect failed to " + plan.host + ":" + std::to_string(plan.port) +
                 " (all " + std::to_string(plan.candidates.size()) +
                 (usingBackupDns ? " backup DNS addresses failed; check proxy routing and firewall)"
                                 : " addresses failed; check proxy routing and firewall)"));
            return;
        }
        const auto address = plan.candidates[nextCandidate++];
        const std::weak_ptr<Impl> weak = shared_from_this();
        client = std::make_shared<trantor::TcpClient>(loop, address, "msf");
        client->setConnectionCallback([weak](const trantor::TcpConnectionPtr& conn) {
            if (auto active = weak.lock()) active->onConnected(conn);
        });
        client->setConnectionErrorCallback([weak]() {
            if (auto active = weak.lock()) {
                // Do not destroy the TcpClient while its callback is running.
                active->loop->queueInLoop([weak] {
                    if (auto current = weak.lock(); current && current->state != LinkState::Closed) {
                        auto old = std::move(current->client);
                        if (old) old->stop();
                        current->tryNextAddress();
                    }
                });
            }
        });
        client->setMessageCallback([weak](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
            if (auto active = weak.lock()) active->onData(conn, buf);
        });
        client->connect();
    }

    void cancelDnsTimer() {
        if (dnsTimer != trantor::InvalidTimerId) {
            loop->invalidateTimer(std::exchange(dnsTimer, trantor::InvalidTimerId));
        }
    }

    void startDohFallback(std::string lastError) {
        if (nextDohEndpoint == plan.backupDohEndpoints.size()) {
            fail("msf: DNS failed for " + plan.host + " (" +
                 systemDnsFailure + "; backup DNS: " + backupDnsFailure +
                 "; DoH: " + lastError + ")");
            return;
        }
        const auto endpoint = plan.backupDohEndpoints[nextDohEndpoint++];
        const std::weak_ptr<Impl> weak = shared_from_this();
        net::resolveWithDoh(loop, plan.host, endpoint, [weak](net::DnsResult result) {
            auto self = weak.lock();
            if (!self || self->state == LinkState::Closed) return;
            if (result) {
                const bool fake = self->plan.appendAddresses(*result, self->usingBackupDns);
                if (!self->plan.candidates.empty()) {
                    self->tryNextAddress();
                    return;
                }
                result = std::unexpected(fake ? "only returned fake-IPs" : "no usable addresses");
            }
            self->startDohFallback(result.error());
        });
    }

    void startBackupDns(std::string reason) {
        systemDnsPending = false;
        cancelDnsTimer();
        if (plan.backupDnsServers.empty()) {
            fail("msf: " + reason + " for " + plan.host);
            return;
        }
        usingBackupDns = true;
        systemDnsFailure = std::move(reason);
        const std::weak_ptr<Impl> weak = shared_from_this();
        net::resolveWithBackupDns(loop, plan.host, plan.backupDnsServers, [weak](net::DnsResult result) {
            auto self = weak.lock();
            if (!self || self->state == LinkState::Closed) return;
            if (result) {
                const bool fake = self->plan.appendAddresses(*result, self->usingBackupDns);
                if (!self->plan.candidates.empty()) {
                    self->tryNextAddress();
                    return;
                }
                result = std::unexpected(fake ? "only returned fake-IPs" : "no usable addresses");
            }
            if (!self->plan.backupDohEndpoints.empty()) {
                self->backupDnsFailure = result.error();
                self->startDohFallback({});
                return;
            }
            self->fail("msf: DNS failed for " + self->plan.host + " (" +
                       self->systemDnsFailure + "; backup DNS: " + result.error() + ")");
        });
    }

    void resolveHostname() {
        resolver = trantor::Resolver::newResolver(loop, 10);
        if (!resolver) {
            startBackupDns("system DNS resolver unavailable");
            return;
        }
        systemDnsPending = true;
        const std::weak_ptr<Impl> weak = shared_from_this();
        if (!plan.backupDnsServers.empty()) {
            dnsTimer = loop->runAfter(0.8, [weak] {
                auto self = weak.lock();
                if (!self || !self->systemDnsPending || self->state == LinkState::Closed) return;
                self->dnsTimer = trantor::InvalidTimerId;
                self->startBackupDns("system DNS timed out");
            });
        }
        resolver->resolve(plan.host, trantor::Resolver::ResolverResultsCallback(
            [weak](const std::vector<trantor::InetAddress>& addresses) {
                auto self = weak.lock();
                if (!self || !self->systemDnsPending || self->state == LinkState::Closed) return;
                self->systemDnsPending = false;
                self->cancelDnsTimer();
                const bool fake = self->plan.appendAddresses(addresses, self->usingBackupDns);
                if (self->plan.candidates.empty()) {
                    self->startBackupDns(fake ? "system DNS only returned fake-IPs" :
                                                "system DNS returned no usable address");
                    return;
                }
                self->tryNextAddress();
            }));
    }

    void shutdown() {
        state = LinkState::Closed;
        readyCallback = {};
        frameCallback = {};
        errorCallback = {};
        systemDnsPending = false;
        cancelDnsTimer();
        // Shutdown can be invoked by a ready callback inside the system resolver.
        if (resolver) loop->queueInLoop([oldResolver = std::move(resolver)] {});
        if (client) {
            auto oldClient = std::move(client);
            oldClient->stop();
            oldClient->disconnect();
            // A close callback may be on this client's stack. Keep it alive
            // until the event loop has returned from that callback.
            loop->queueInLoop([oldClient = std::move(oldClient)] {});
        }
    }

    void notifyReady(const std::string& error) {
        if (readyNotified || !readyCallback) {
            return;
        }
        readyNotified = true;
        auto cb = readyCallback;
        cb(error);
    }

    void fail(const std::string& error) {
        if (state == LinkState::Closed) {
            return;
        }
        state = LinkState::Closed;
        notifyReady(error);
        auto cb = errorCallback;
        if (cb) cb(error);
        if (client) {
            client->disconnect();
        }
    }

    void onConnected(const trantor::TcpConnectionPtr& conn) {
        if (state == LinkState::Closed) {
            if (conn->connected()) conn->forceClose();
            return;
        }
        if (!conn->connected()) {
            if (state != LinkState::Closed) {
                state = LinkState::Closed;
                notifyReady("msf: connection closed");
                auto cb = errorCallback;
                if (cb) cb("msf: connection closed");
            }
            return;
        }
        if (options.proxyHost.empty()) {
            state = LinkState::Ready;
            notifyReady({});
            return;
        }
        const std::string authority =
            (options.host.find(':') == std::string::npos ? options.host : "[" + options.host + "]") +
            ":" + std::to_string(options.port);
        conn->send("CONNECT " + authority + " HTTP/1.1\r\nHost: " + authority + "\r\n\r\n");
        state = LinkState::ProxyHandshake;
    }

    void onData(const trantor::TcpConnectionPtr&, trantor::MsgBuffer* buf) {
        const std::size_t n = buf->readableBytes();
        if (n > kMaxFrameSize || buffer.size() > kMaxFrameSize - n) {
            buf->retrieve(n);
            fail("msf: receive buffer limit exceeded");
            return;
        }
        buffer.append(buf->peek(), n);
        buf->retrieve(n);

        if (state == LinkState::ProxyHandshake) {
            const auto headerEnd = buffer.find("\r\n\r\n");
            if (headerEnd == std::string::npos) {
                if (buffer.size() > kMaxProxyHeaderSize) {
                    fail("msf: proxy response headers too large");
                }
                return;
            }
            if (headerEnd > kMaxProxyHeaderSize) {
                fail("msf: proxy response headers too large");
                return;
            }
            const auto statusLine = buffer.substr(0, buffer.find("\r\n"));
            if (!(statusLine.starts_with("HTTP/1.0 200 ") ||
                  statusLine.starts_with("HTTP/1.1 200 ") ||
                  statusLine == "HTTP/1.0 200" || statusLine == "HTTP/1.1 200")) {
                fail("msf: proxy CONNECT rejected");
                return;
            }
            buffer.erase(0, headerEnd + 4);
            state = LinkState::Ready;
            notifyReady({});
        }

        if (state != LinkState::Ready) {
            return;
        }
        while (buffer.size() >= 4) {
            const std::uint32_t total = codec::loadBe32(
                reinterpret_cast<const std::uint8_t*>(buffer.data()));
            if (total < 4 || total > kMaxFrameSize) {
                fail("msf: invalid frame length " + std::to_string(total));
                return;
            }
            if (buffer.size() < total) {
                break;
            }
            std::vector<std::uint8_t> frame(buffer.begin(), buffer.begin() + total);
            buffer.erase(0, total);
            auto cb = frameCallback;
            if (cb) cb(std::move(frame));
            if (state != LinkState::Ready) return;
        }
    }
};

MsfClient::MsfClient(trantor::EventLoop* loop) : impl_(std::make_shared<Impl>(loop)) {}

MsfClient::~MsfClient() {
    auto impl = std::move(impl_);
    if (impl->loop->isInLoopThread()) {
        impl->shutdown();
        return;
    }
    std::promise<void> finished;
    auto done = finished.get_future();
    impl->loop->runInLoop([impl, &finished] {
        impl->shutdown();
        // TcpClient shutdown can itself queue connector work. Wait for an
        // additional loop turn before the owning thread is allowed to quit.
        impl->loop->queueInLoop([impl, &finished] { finished.set_value(); });
    });
    done.wait();
}

void MsfClient::start(const MsfOptions& options, ReadyCallback onReady) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, options, onReady = std::move(onReady)]() mutable {
        if (impl->started) {
            if (onReady) onReady("msf: client already started");
            return;
        }
        impl->started = true;
        impl->options = options;
        impl->readyCallback = std::move(onReady);
        auto plan = detail::planAddresses(options.host, options.port, options.proxyHost,
                                          options.proxyPort, options.backupDnsServers);
        if (!plan) {
            impl->fail("msf: invalid endpoint");
            return;
        }
        impl->plan = std::move(*plan);
        if (!impl->plan.candidates.empty()) {
            impl->tryNextAddress();
            return;
        }
        impl->resolveHostname();
    });
}

void MsfClient::setFrameCallback(FrameCallback cb) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, cb = std::move(cb)]() mutable {
        impl->frameCallback = std::move(cb);
    });
}

void MsfClient::setErrorCallback(ErrorCallback cb) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, cb = std::move(cb)]() mutable {
        impl->errorCallback = std::move(cb);
    });
}

void MsfClient::send(std::vector<std::uint8_t> frame) {
    auto impl = impl_;
    impl->loop->runInLoop([impl, frame = std::move(frame)] {
        if (impl->state != LinkState::Ready || !impl->client) {
            auto cb = impl->errorCallback;
            if (cb) cb("msf: send before connection ready");
            return;
        }
        auto conn = impl->client->connection();
        if (!conn || !conn->connected()) {
            auto cb = impl->errorCallback;
            if (cb) cb("msf: send on closed connection");
            return;
        }
        conn->send(reinterpret_cast<const char*>(frame.data()), frame.size());
    });
}

void MsfClient::stop() {
    auto impl = impl_;
    impl->loop->runInLoop([impl] { impl->shutdown(); });
}

} // namespace deepsuki::qqnt::msf
