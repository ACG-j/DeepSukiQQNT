module;
#include <trantor/net/TcpConnection.h>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.ws_actions;
import std;
import deepsuki.qqnt.net.websocket;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.onebot11.action_router;

namespace deepsuki::qqnt::onebot11 {

namespace {

void handleWsTextFrame(
    ActionRouter& actions,
    const trantor::TcpConnectionPtr& conn,
    WsRole role,
    std::string_view payload,
    bool maskOutgoing) {
    if (role == WsRole::EventOnly) {
        return;
    }
    auto parsed = nlohmann::json::parse(payload, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        net::sendWsText(conn, errResp(1400, "Invalid JSON payload").dump(), maskOutgoing);
        return;
    }

    std::optional<nlohmann::json> echo;
    if (parsed.contains("echo")) {
        echo = std::move(parsed.at("echo"));
    }
    std::weak_ptr<trantor::TcpConnection> weakConn = conn;
    auto reply = [weakConn, maskOutgoing, echo = std::move(echo)](nlohmann::json response) {
        if (auto locked = weakConn.lock(); locked && locked->connected()) {
            if (echo) response["echo"] = *echo;
            net::sendWsText(locked, response.dump(), maskOutgoing);
        }
    };
    if (!parsed.contains("action") || !parsed.at("action").is_string()) {
        reply(errResp(1400, "Missing 'action'"));
        return;
    }
    const std::string action = parsed.at("action").get<std::string>();
    const nlohmann::json params =
        (parsed.contains("params") && parsed.at("params").is_object())
            ? parsed.at("params")
            : nlohmann::json::object();

    actions.invokeAction(action, params, std::move(reply));
}

} // namespace

void drainWsActions(
    ActionRouter& actions,
    const trantor::TcpConnectionPtr& conn,
    std::string& buffer,
    net::WsReaderState& reader,
    WsRole role,
    bool maskOutgoing) {
    net::drainWsFrames(conn, buffer, reader, maskOutgoing, [&](std::string_view payload) {
        handleWsTextFrame(actions, conn, role, payload, maskOutgoing);
    });
}

} // namespace deepsuki::qqnt::onebot11
