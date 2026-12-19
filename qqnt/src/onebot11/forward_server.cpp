module;
// TcpServer pulls in <unordered_set> via TimingWheel. Avoid merging its
// declarations with the std BMI on Arm GCC.
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <unordered_map>
#include <cstddef>
#include <cstdint>
#include <openssl/crypto.h>
#include <trantor/net/EventLoop.h>
#include <trantor/net/InetAddress.h>
#include <trantor/net/TcpConnection.h>
#include <trantor/utils/MsgBuffer.h>
#include <trantor/net/TcpServer.h>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.forward_server;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_server;
import deepsuki.qqnt.net.websocket;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.onebot11.action_router;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.meta_events;
import deepsuki.qqnt.onebot11.ws_actions;

namespace deepsuki::qqnt::onebot11 {

namespace {

struct ConnSession {
    enum class Mode {
        Http,
        WebSocket,
    };

    Mode mode{Mode::Http};
    WsRole role{WsRole::Universal};
    std::string buffer;
    net::WsReaderState reader;
};

void sendHttpResponse(
    const trantor::TcpConnectionPtr& conn,
    int statusCode,
    std::string_view reason,
    std::string_view contentType,
    std::string_view body,
    bool closeConnection = true) {
    if (!conn || !conn->connected()) {
        return;
    }
    std::string resp =
        "HTTP/1.1 " + std::to_string(statusCode) + " " + std::string(reason) + "\r\n"
        "Content-Type: " + std::string(contentType) + "\r\n"
        "Content-Length: " + std::to_string(body.size()) + "\r\n"
        "Cache-Control: no-store\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Connection: " + std::string(closeConnection ? "close" : "keep-alive") + "\r\n\r\n";
    resp.append(body);
    conn->send(resp);
    if (closeConnection) {
        conn->shutdown();
    }
}

bool checkAuth(const OneBot11Config& config, const net::HttpRequest& req, int& outStatus) {
    if (config.managementOnly && req.headers.contains("origin")) {
        outStatus = 403;
        return false;
    }
    if (config.managementOnly && (config.accessToken.empty() || req.query.contains("access_token"))) {
        outStatus = 401;
        return false;
    }
    if (config.accessToken.empty()) {
        return true;
    }
    std::string provided;
    if (auto authIt = req.headers.find("authorization"); authIt != req.headers.end()) {
        const std::string lower = net::toLowerAscii(authIt->second);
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
        outStatus = 401;
        return false;
    }
    if (provided.size() != config.accessToken.size() ||
        CRYPTO_memcmp(provided.data(), config.accessToken.data(), provided.size()) != 0) {
        outStatus = 403;
        return false;
    }
    return true;
}

nlohmann::json queryMapToParams(const std::unordered_map<std::string, std::string>& q) {
    nlohmann::json params = nlohmann::json::object();
    for (const auto& [k, v] : q) {
        if (k == "access_token") {
            continue;
        }
        if (v == "true") {
            params[k] = true;
        } else if (v == "false") {
            params[k] = false;
        } else {
            params[k] = v;
        }
    }
    return params;
}

} // namespace

ForwardServer::ForwardServer(trantor::EventLoop* eventLoop, std::shared_ptr<const OneBot11Config> cfg,
                             std::shared_ptr<ActionRouter> router, MetaEvents events)
    : loop(eventLoop), config(std::move(cfg)), actions(std::move(router)), meta(std::move(events)) {}

ForwardServer::~ForwardServer() = default;

std::unique_ptr<trantor::TcpServer> ForwardServer::listen(uint16_t port, bool allowHttp, bool allowWs) {
    const auto& host = config->host;
    auto server = std::make_unique<trantor::TcpServer>(
        loop, trantor::InetAddress(host, port, host.find(':') != std::string::npos),
        allowHttp ? "OneBot11HTTP" : "OneBot11WS", true, false);
    server->setConnectionCallback([weak = weak_from_this()](const trantor::TcpConnectionPtr& conn) {
        if (auto self = weak.lock(); self && !conn->connected()) {
            std::lock_guard lock(self->wsMutex);
            self->wsClients.erase(conn);
        }
    });
    server->setRecvMessageCallback([weak = weak_from_this(), allowHttp, allowWs](
                                       const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buffer) {
        if (auto self = weak.lock()) {
            self->receive(conn, buffer, allowHttp, allowWs);
        }
    });
    server->start();
    return server;
}

void ForwardServer::start() {
    const bool shared = config->enableHttp && config->enableWs &&
        (config->sharePort || (config->httpPort != 0 && config->httpPort == config->wsPort));
    if (config->enableHttp) {
        primaryServer = listen(config->httpPort, true, shared);
        const auto port = primaryServer->address().toPort();
        boundHttpPort.store(port);
        if (shared) boundWsPort.store(port);
    }
    if (config->enableWs && !shared) {
        secondaryWsServer = listen(config->wsPort, false, true);
        boundWsPort.store(secondaryWsServer->address().toPort());
    }
}

void ForwardServer::closeWebSockets() {
    decltype(wsClients) clients;
    {
        std::lock_guard lock(wsMutex);
        clients.swap(wsClients);
    }
    for (const auto& [conn, role] : clients) {
        if (conn && conn->connected()) conn->forceClose();
    }
}

void ForwardServer::stopListeners() {
    if (primaryServer) {
        primaryServer->stop();
        primaryServer.reset();
    }
    if (secondaryWsServer) {
        secondaryWsServer->stop();
        secondaryWsServer.reset();
    }
    boundHttpPort.store(0);
    boundWsPort.store(0);
}

uint16_t ForwardServer::httpPort() const noexcept {
    return boundHttpPort.load();
}

uint16_t ForwardServer::wsPort() const noexcept {
    return boundWsPort.load();
}

size_t ForwardServer::wsCount() const noexcept {
    std::lock_guard lock(wsMutex);
    return wsClients.size();
}

void ForwardServer::broadcast(std::string_view text) {
    std::vector<trantor::TcpConnectionPtr> targets;
    {
        std::lock_guard lock(wsMutex);
        for (const auto& [conn, role] : wsClients) {
            if (role == WsRole::Universal || role == WsRole::EventOnly) {
                targets.push_back(conn);
            }
        }
    }
    for (const auto& conn : targets) {
        net::sendWsText(conn, text);
    }
}

void ForwardServer::receive(
    const trantor::TcpConnectionPtr& conn,
    trantor::MsgBuffer* msgBuf,
    bool allowHttp,
    bool allowWs) {
    auto ctx = conn->getContext<ConnSession>();
    if (!ctx) {
        ctx = std::make_shared<ConnSession>();
        conn->setContext(ctx);
    }

    ctx->buffer.append(msgBuf->peek(), msgBuf->readableBytes());
    msgBuf->retrieveAll();

    if (ctx->mode == ConnSession::Mode::WebSocket) {
        drainWsActions(*actions, conn, ctx->buffer, ctx->reader, ctx->role, false);
        return;
    }

    while (ctx->mode == ConnSession::Mode::Http) {
        bool malformed = false;
        auto reqOpt = net::tryConsumeHttpRequest(ctx->buffer, malformed);
        if (malformed) {
            sendHttpResponse(conn, 400, "Bad Request", "application/json", errResp(1400, "Malformed HTTP request").dump(), true);
            return;
        }
        if (!reqOpt.has_value()) {
            return;
        }

        const net::HttpRequest& req = *reqOpt;
        int authFailCode = 401;
        if (!checkAuth(*config, req, authFailCode)) {
            sendHttpResponse(
                conn,
                authFailCode,
                authFailCode == 401 ? "Unauthorized" : "Forbidden",
                "application/json",
                errResp(authFailCode == 401 ? 1401 : 1403, "Invalid or missing access_token").dump(),
                true);
            return;
        }

        const auto upgradeIt = req.headers.find("upgrade");
        const bool isWsUpgrade =
            upgradeIt != req.headers.end() && net::toLowerAscii(upgradeIt->second) == "websocket";
        if (isWsUpgrade) {
            if (!allowWs) {
                sendHttpResponse(conn, 404, "Not Found", "application/json", errResp(1404, "WebSocket disabled on this port").dump(), true);
                return;
            }
            auto keyIt = req.headers.find("sec-websocket-key");
            if (keyIt == req.headers.end() || keyIt->second.empty()) {
                sendHttpResponse(conn, 400, "Bad Request", "application/json", errResp(1400, "Missing Sec-WebSocket-Key").dump(), true);
                return;
            }

            WsRole role = WsRole::Universal;
            if (req.path == "/event" || req.path == "/event/") {
                role = WsRole::EventOnly;
            } else if (req.path == "/api" || req.path == "/api/") {
                role = WsRole::ApiOnly;
            } else if (req.path != "/" && req.path != "/universal" && req.path != "/universal/") {
                sendHttpResponse(conn, 404, "Not Found", "application/json", errResp(1404, "Unknown WebSocket endpoint").dump(), true);
                return;
            }

            const std::string accept = net::computeWsAcceptKey(keyIt->second);
            const std::string handshake =
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                "Sec-WebSocket-Accept: " + accept + "\r\n\r\n";
            conn->send(handshake);

            ctx->mode = ConnSession::Mode::WebSocket;
            ctx->role = role;
            {
                std::lock_guard lock(wsMutex);
                wsClients[conn] = role;
            }
            if (role == WsRole::Universal || role == WsRole::EventOnly) {
                net::sendWsText(conn, meta.lifecycle("connect").dump(), false);
            }
            drainWsActions(*actions, conn, ctx->buffer, ctx->reader, role, false);
            return;
        }

        if (!allowHttp) {
            sendHttpResponse(conn, 404, "Not Found", "application/json", errResp(1404, "HTTP disabled on this port").dump(), true);
            return;
        }

        std::string action = req.path;
        while (!action.empty() && action.front() == '/') {
            action.erase(action.begin());
        }
        while (!action.empty() && action.back() == '/') {
            action.pop_back();
        }
        if (action.empty()) {
            sendHttpResponse(conn, 404, "Not Found", "application/json", errResp(1404, "Action path required").dump(), true);
            return;
        }
        if (config->managementOnly) {
            const bool isRead = action == "management/capabilities" || action == "management/status" ||
                action == "management/config" || action == "management/suki" || action == "management/qr" || action == "management/logs";
            if ((isRead && req.method != "get") || (!isRead && req.method != "post")) {
                sendHttpResponse(conn, 405, "Method Not Allowed", "application/json",
                                 errResp(1405, "Method not allowed").dump(), true);
                return;
            }
        }

        nlohmann::json params = queryMapToParams(req.query);
        if (req.method == "post" && !req.body.empty()) {
            const auto ctIt = req.headers.find("content-type");
            const std::string ct = (ctIt != req.headers.end()) ? net::toLowerAscii(ctIt->second) : "";
            if (ct.find("application/x-www-form-urlencoded") != std::string::npos) {
                auto form = net::parseFormOrQuery(req.body);
                for (const auto& [k, v] : form) {
                    params[k] = v;
                }
            } else {
                auto bodyJson = nlohmann::json::parse(req.body, nullptr, false);
                if (bodyJson.is_discarded() || !bodyJson.is_object()) {
                    sendHttpResponse(conn, 400, "Bad Request", "application/json", errResp(1400, "Invalid JSON request body").dump(), true);
                    return;
                }
                for (auto it = bodyJson.begin(); it != bodyJson.end(); ++it) {
                    params[it.key()] = it.value();
                }
            }
        } else if (req.method != "get" && req.method != "post") {
            sendHttpResponse(conn, 405, "Method Not Allowed", "application/json", errResp(1405, "Method not allowed").dump(), true);
            return;
        }

        bool closeAfter = true;
        if (auto connIt = req.headers.find("connection"); connIt != req.headers.end()) {
            if (net::toLowerAscii(connIt->second) == "keep-alive") {
                closeAfter = false;
            }
        }

        std::weak_ptr<trantor::TcpConnection> weakConn = conn;
        actions->invokeAction(
            action,
            params,
            [weakConn, closeAfter](nlohmann::json resp) {
                if (auto locked = weakConn.lock(); locked && locked->connected()) {
                    sendHttpResponse(
                        locked,
                        200,
                        "OK",
                        "application/json; charset=utf-8",
                        resp.dump(),
                        closeAfter);
                }
            });
        if (closeAfter) {
            return;
        }
    }
}

} // namespace deepsuki::qqnt::onebot11
