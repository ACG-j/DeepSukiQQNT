module;
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <openssl/rand.h>
#include <trantor/net/EventLoop.h>
#include <trantor/net/InetAddress.h>
#include <trantor/net/Resolver.h>
#include <trantor/net/TcpClient.h>
#include <trantor/net/TcpConnection.h>
#include <trantor/utils/MsgBuffer.h>
#include <trantor/net/TLSPolicy.h>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.reverse_ws;
import std;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.websocket;
import deepsuki.qqnt.onebot11.action_router;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.meta_events;
import deepsuki.qqnt.onebot11.server_lifetime;
import deepsuki.qqnt.onebot11.ws_actions;

namespace deepsuki::qqnt::onebot11 {

struct ReverseWs::Link {
    net::ParsedEndpointUrl url;
    std::shared_ptr<trantor::TcpClient> client;
    std::shared_ptr<trantor::Resolver> resolver;
    trantor::TcpConnectionPtr conn;
    bool upgraded{false};
    bool stopped{false};
    bool retryScheduled{false};
    std::string buf;
    net::WsReaderState reader;
    std::string expectedAccept;
};

ReverseWs::ReverseWs(std::shared_ptr<const ServerLifetime> state, std::shared_ptr<const OneBot11Config> cfg,
                     std::shared_ptr<ActionRouter> router, MetaEvents events)
    : lifetime(std::move(state)), config(std::move(cfg)), actions(std::move(router)), meta(std::move(events)) {}

void ReverseWs::start() {
    for (const auto& url : config->reverseWsUrls) {
        auto parsed = net::parseSimpleUrl(url);
        if (!parsed || (parsed->scheme != "ws" && parsed->scheme != "wss")) continue;
        auto link = std::make_shared<Link>();
        link->url = std::move(*parsed);
        {
            std::lock_guard lock(wsMutex);
            reverseLinks.push_back(link);
        }
        resolve(link);
    }
}

void ReverseWs::stop() {
    decltype(reverseLinks) links;
    {
        std::lock_guard lock(wsMutex);
        links.swap(reverseLinks);
    }
    for (const auto& link : links) {
        link->stopped = true;
        link->resolver.reset();
        if (link->client) {
            link->client->disconnect();
            link->client.reset();
        }
        link->conn.reset();
    }
}

void ReverseWs::broadcast(std::string_view text) {
    std::lock_guard lock(wsMutex);
    for (const auto& link : reverseLinks) {
        if (link->upgraded && link->conn && link->conn->connected()) {
            net::sendWsText(link->conn, text, true);
        }
    }
}

void ReverseWs::scheduleRetry(const std::shared_ptr<Link>& link) {
    if (link->stopped || !lifetime->running.load() || link->retryScheduled) return;
    link->retryScheduled = true;
    const double delay = static_cast<double>(std::max<uint32_t>(config->reverseWsReconnectMs, 200)) / 1000.0;
    auto weakThis = weak_from_this();
    lifetime->loop->runAfter(delay, [weakThis, link]() {
        link->retryScheduled = false;
        if (auto self = weakThis.lock()) self->resolve(link);
    });
}

void ReverseWs::resolve(const std::shared_ptr<Link>& link) {
    if (link->stopped || !lifetime->running.load()) {
        return;
    }
    // A reverse WebSocket is registered by the peer using X-Self-ID.
    // Wait for the session identity so API replies can be routed to it.
    if (meta.selfId() == 0) {
        auto weakThis = weak_from_this();
        lifetime->loop->runAfter(1.0, [weakThis, link]() {
            if (auto self = weakThis.lock()) {
                self->resolve(link);
            }
        });
        return;
    }
    link->upgraded = false;
    link->buf.clear();
    link->reader = {};  // A continuation cannot complete a previous connection's message.
    const bool ipv6 = link->url.host.find(':') != std::string::npos;
    const trantor::InetAddress numeric(link->url.host, link->url.port, ipv6);
    if (!numeric.isUnspecified()) {
        connect(link, numeric);
        return;
    }
    link->resolver = trantor::Resolver::newResolver(lifetime->loop, 10);
    if (!link->resolver) { scheduleRetry(link); return; }
    auto weakThis = weak_from_this();
    std::weak_ptr<Link> weakLink = link;
    link->resolver->resolve(link->url.host, trantor::Resolver::ResolverResultsCallback(
        [weakThis, weakLink](const std::vector<trantor::InetAddress>& addresses) {
            auto self = weakThis.lock();
            auto current = weakLink.lock();
            if (!self || !current || current->stopped || !self->lifetime->running.load()) return;
            // c-ares 1.34 asserts if ares_destroy runs inside its own callback.
            auto resolver = std::move(current->resolver);
            if (resolver) {
                self->lifetime->loop->queueInLoop([resolver]() {});
            }
            const trantor::InetAddress* selected = nullptr;
            for (const auto& address : addresses) {
                if (!address.isUnspecified()) {
                    if (!selected || !address.isIpV6()) selected = &address;
                    if (!address.isIpV6()) break;
                }
            }
            if (selected) {
                self->connect(current, trantor::InetAddress(
                    selected->toIp(), current->url.port, selected->isIpV6()));
                return;
            }
            self->scheduleRetry(current);
        }));
}

void ReverseWs::connect(const std::shared_ptr<Link>& link, const trantor::InetAddress& address) {
    if (link->stopped || !lifetime->running.load()) return;
    link->client = std::make_shared<trantor::TcpClient>(
        lifetime->loop, address, "OB11ReverseWS");
    if (link->url.scheme == "wss") link->client->enableSSL(trantor::TLSPolicy::defaultClientPolicy(link->url.host));

    auto weakThis = weak_from_this();
    link->client->setConnectionCallback(
        [weakThis, link](const trantor::TcpConnectionPtr& conn) {
            auto self = weakThis.lock();
            if (!self || link->stopped || !self->lifetime->running.load()) {
                return;
            }
            if (conn->connected()) {
                link->conn = conn;
                std::array<uint8_t, 16> rawKey{};
                if (RAND_bytes(rawKey.data(), static_cast<int>(rawKey.size())) != 1) {
                    rawKey.fill(0x55);
                }
                const auto key = net::base64Encode(rawKey);
                link->expectedAccept = net::computeWsAcceptKey(key);
                std::string req =
                    "GET " + link->url.path + " HTTP/1.1\r\n"
                    "Host: " + (link->url.host.find(':') == std::string::npos ? link->url.host : "[" + link->url.host + "]") + ":" + std::to_string(link->url.port) + "\r\n"
                    "Upgrade: websocket\r\n"
                    "Connection: Upgrade\r\n"
                    "Sec-WebSocket-Key: " + key + "\r\n"
                    "Sec-WebSocket-Version: 13\r\n"
                    "X-Self-ID: " + std::to_string(self->meta.selfId()) + "\r\n"
                    "X-Client-Role: Universal\r\n";
                if (!self->config->accessToken.empty()) {
                    req += "Authorization: Bearer " + self->config->accessToken + "\r\n";
                }
                req += "\r\n";
                conn->send(req);
            } else {
                link->upgraded = false;
                link->conn.reset();
                self->scheduleRetry(link);
            }
        });

    link->client->setConnectionErrorCallback([weakThis, link]() {
        if (auto self = weakThis.lock()) self->scheduleRetry(link);
    });

    link->client->setMessageCallback(
        [weakThis, link](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
            auto self = weakThis.lock();
            if (!self || link->stopped || !self->lifetime->running.load()) {
                buf->retrieveAll();
                return;
            }
            link->buf.append(buf->peek(), buf->readableBytes());
            buf->retrieveAll();
            if (!link->upgraded) {
                const size_t hdrEnd = link->buf.find("\r\n\r\n");
                if (hdrEnd == std::string::npos) {
                    if (link->buf.size() > 65536) conn->shutdown();
                    return;
                }
                if (hdrEnd > 65536) { conn->shutdown(); return; }
                const std::string hdr = link->buf.substr(0, hdrEnd);
                link->buf.erase(0, hdrEnd + 4);
                std::istringstream lines(hdr);
                std::string line;
                std::getline(lines, line);
                const bool switching = line.find(" 101 ") != std::string::npos;
                std::string accept;
                while (std::getline(lines, line)) {
                    const auto colon = line.find(':');
                    if (colon != std::string::npos && net::toLowerAscii(net::trimAscii(line.substr(0, colon))) == "sec-websocket-accept")
                        accept = net::trimAscii(line.substr(colon + 1));
                }
                if (!switching || accept != link->expectedAccept) {
                    conn->shutdown();
                    return;
                }
                link->upgraded = true;
                net::sendWsText(conn, self->meta.lifecycle("connect").dump(), true);
            }
            drainWsActions(*self->actions, conn, link->buf, link->reader, WsRole::Universal, true);
        });

    link->client->connect();
}

} // namespace deepsuki::qqnt::onebot11
