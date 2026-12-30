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
#include <ctime>
#include <unordered_set>

module deepsuki.qqnt.milky.server;
import nlohmann.json;
import mcpplibs.mwrap.trantor;
import deepsuki.qqnt.milky.api_router;
import deepsuki.qqnt.milky.protocol_adapter;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_server;
import deepsuki.qqnt.net.websocket;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;

namespace deepsuki::qqnt::milky {
namespace {

using detail::milkyErr;
using detail::toMilkyIncomingMessage;

struct MilkyConnState {
    bool isWs{false};
    std::string buffer;
    net::WsReaderState wsState;
};

}  // namespace

struct MilkyServer::Impl {
    trantor::EventLoop* loop{nullptr};
    detail::ApiContext api;
    MilkyConfig config;

    std::atomic<uint16_t> boundPort{0};
    std::unique_ptr<trantor::TcpServer> server;
    uint64_t listenerId{0};
    std::weak_ptr<Impl> selfWeak;

    std::mutex wsMutex;
    std::unordered_set<trantor::TcpConnectionPtr> wsClients;

    Impl(trantor::EventLoop* l, std::shared_ptr<runtime::BotClient> c, MilkyConfig cfg)
        : loop(l), api{std::move(c)}, config(std::move(cfg)) {}

    uint64_t selfId() const noexcept {
        return (api.client && api.client->session()) ? api.client->session()->uin() : 0;
    }

    void broadcastEvent(std::string_view eventType, nlohmann::json data) {
        const auto time = static_cast<int64_t>(std::time(nullptr));
        const std::string payload = detail::encodeMilkyEvent(time, selfId(), eventType, std::move(data));
        std::vector<trantor::TcpConnectionPtr> targets;
        {
            std::lock_guard lock(wsMutex);
            targets.assign(wsClients.begin(), wsClients.end());
        }
        for (const auto& conn : targets) {
            net::sendWsText(conn, payload, false);
        }
    }

    void hookBotClient() {
        if (!api.client) return;
        std::weak_ptr<Impl> weakThis = selfWeak;
        runtime::BotClientCallbacks cbs;
        cbs.onMessage = [weakThis](const protocol::BotMessage& msg, int64_t) {
            if (auto self = weakThis.lock(); self && self->api.running()) {
                if (msg.isOutgoing && !self->config.reportSelfMessage) {
                    return;
                }
                self->broadcastEvent("message_receive", toMilkyIncomingMessage(msg));
                if (msg.chatType == protocol::ChatType::Group) {
                    for (const auto& seg : msg.segments) {
                        if (seg.kind != protocol::SegmentKind::File) continue;
                        self->broadcastEvent("group_file_upload", {
                            {"group_id", msg.peerUin},
                            {"user_id", msg.senderUin},
                            {"file_id", seg.fileId},
                            {"file_name", seg.fileName},
                            {"file_size", seg.fileSize},
                        });
                    }
                }
            }
        };
        cbs.onNotice = [weakThis](const protocol::PushEvent& notice) {
            auto self = weakThis.lock();
            if (!self || !self->api.running()) return;
            if (auto event = detail::toMilkyNotice(notice)) {
                auto& [type, data] = *event;
                self->broadcastEvent(type, std::move(data));
            }
        };
        cbs.onRequest = [weakThis](const protocol::PushEvent& req) {
            auto self = weakThis.lock();
            if (!self || !self->api.running()) return;
            if (auto event = detail::toMilkyRequest(req)) {
                auto& [type, data] = *event;
                self->broadcastEvent(type, std::move(data));
            }
        };
        if (listenerId != 0) {
            api.client->removeListener(listenerId);
        }
        listenerId = api.client->addListener(std::move(cbs));
    }

    void handleRecv(const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* msgBuf) {
        auto ctx = conn->getContext<MilkyConnState>();
        if (!ctx) {
            ctx = std::make_shared<MilkyConnState>();
            conn->setContext(ctx);
        }
        ctx->buffer.append(msgBuf->peek(), msgBuf->readableBytes());
        msgBuf->retrieveAll();

        if (ctx->isWs) {
            net::drainWsFrames(conn, ctx->buffer, ctx->wsState, false, nullptr);
            return;
        }

        bool malformed = false;
        auto reqOpt = net::tryConsumeHttpRequest(ctx->buffer, malformed);
        if (malformed) {
            net::sendHttpJsonResponse(conn, 400, "Bad Request", milkyErr(400, "Malformed HTTP request").dump(), true);
            return;
        }
        if (!reqOpt.has_value()) {
            return;
        }

        const auto& req = *reqOpt;
        if (req.method == "options") {
            std::string resp =
                "HTTP/1.1 204 No Content\r\n"
                "Access-Control-Allow-Origin: " + config.allowCorsOrigins + "\r\n"
                "Access-Control-Allow-Methods: OPTIONS, POST, GET\r\n"
                "Access-Control-Allow-Headers: *\r\n"
                "Connection: close\r\n\r\n";
            conn->send(resp);
            conn->shutdown();
            return;
        }

        int authStatus = 401;
        if (!net::checkBearerOrQueryToken(req, config.accessToken, authStatus)) {
            net::sendHttpJsonResponse(
                conn,
                authStatus,
                authStatus == 401 ? "Unauthorized" : "Forbidden",
                milkyErr(authStatus, "Invalid or missing access_token").dump(),
                true);
            return;
        }

        const auto upIt = req.headers.find("upgrade");
        if (upIt != req.headers.end() && net::toLowerAscii(upIt->second) == "websocket") {
            if (req.path != "/event" && req.path != "/event/") {
                net::sendHttpJsonResponse(conn, 404, "Not Found", milkyErr(404, "Milky WebSocket endpoint is /event").dump(), true);
                return;
            }
            const auto keyIt = req.headers.find("sec-websocket-key");
            if (keyIt == req.headers.end()) {
                net::sendHttpJsonResponse(conn, 400, "Bad Request", milkyErr(400, "Missing Sec-WebSocket-Key").dump(), true);
                return;
            }
            const std::string handshake =
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                "Sec-WebSocket-Accept: " + net::computeWsAcceptKey(keyIt->second) + "\r\n\r\n";
            conn->send(handshake);
            ctx->isWs = true;
            {
                std::lock_guard lock(wsMutex);
                wsClients.insert(conn);
            }
            return;
        }

        if (req.method != "post" || req.path.rfind("/api/", 0) != 0) {
            net::sendHttpJsonResponse(conn, 404, "Not Found", milkyErr(404, "Expected POST /api/{endpoint}").dump(), true);
            return;
        }

        const std::string endpoint = req.path.substr(5);
        auto bodyJson = req.body.empty() ? nlohmann::json::object() : nlohmann::json::parse(req.body, nullptr, false);
        if (bodyJson.is_discarded() || !bodyJson.is_object()) {
            net::sendHttpJsonResponse(conn, 400, "Bad Request", milkyErr(400, "Invalid JSON body").dump(), true);
            return;
        }

        std::weak_ptr<trantor::TcpConnection> weakConn = conn;
        // Share the original Impl control block, not an independent routing lifetime.
        auto context = std::shared_ptr<detail::ApiContext>(selfWeak.lock(), &api);
        detail::dispatchApi(context, endpoint, bodyJson, [weakConn](nlohmann::json resp) {
            if (auto locked = weakConn.lock(); locked && locked->connected()) {
                net::sendHttpJsonResponse(locked, 200, "OK", resp.dump(), true);
            }
        });
    }
};

MilkyServer::MilkyServer(
    trantor::EventLoop* loop,
    std::shared_ptr<runtime::BotClient> client,
    MilkyConfig config)
    : impl_(std::make_shared<Impl>(loop, std::move(client), std::move(config))) {
    impl_->selfWeak = impl_;
}

MilkyServer::~MilkyServer() {
    stop();
}

void MilkyServer::start() {
    if (!impl_->loop || !impl_->api.start()) {
        return;
    }
    impl_->hookBotClient();
    impl_->server = std::make_unique<trantor::TcpServer>(
        impl_->loop,
        trantor::InetAddress(impl_->config.host, impl_->config.port),
        "MilkyHTTP",
        true,
        false);
    impl_->server->setConnectionCallback([impl = impl_](const trantor::TcpConnectionPtr& conn) {
        if (!conn->connected()) {
            std::lock_guard lock(impl->wsMutex);
            impl->wsClients.erase(conn);
        }
    });
    impl_->server->setRecvMessageCallback(
        [impl = impl_](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
            impl->handleRecv(conn, buf);
        });
    impl_->server->start();
    impl_->boundPort.store(impl_->server->address().toPort());
}

void MilkyServer::stop() {
    if (!impl_ || !impl_->api.stop()) {
        return;
    }
    if (impl_->api.client && impl_->listenerId != 0) {
        impl_->api.client->removeListener(impl_->listenerId);
        impl_->listenerId = 0;
    }
    std::vector<trantor::TcpConnectionPtr> toClose;
    {
        std::lock_guard lock(impl_->wsMutex);
        toClose.assign(impl_->wsClients.begin(), impl_->wsClients.end());
        impl_->wsClients.clear();
    }
    for (const auto& conn : toClose) {
        if (conn && conn->connected()) {
            conn->forceClose();
        }
    }
    if (impl_->server) {
        impl_->server->stop();
        impl_->server.reset();
    }
    impl_->boundPort.store(0);
}

bool MilkyServer::isRunning() const noexcept { return impl_ && impl_->api.running(); }
uint16_t MilkyServer::port() const noexcept { return impl_ ? impl_->boundPort.load() : 0; }
size_t MilkyServer::wsClientCount() const noexcept {
    if (!impl_) return 0;
    std::lock_guard lock(impl_->wsMutex);
    return impl_->wsClients.size();
}

}  // namespace deepsuki::qqnt::milky
