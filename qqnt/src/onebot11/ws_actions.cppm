module;
#include <string>
#include <trantor/net/TcpConnection.h>

export module deepsuki.qqnt.onebot11.ws_actions;
import deepsuki.qqnt.net.websocket;
import deepsuki.qqnt.onebot11.action_router;

export namespace deepsuki::qqnt::onebot11 {

enum class WsRole {
    Universal,
    ApiOnly,
    EventOnly,
};

void drainWsActions(
    ActionRouter& actions,
    const trantor::TcpConnectionPtr& conn,
    std::string& buffer,
    net::WsReaderState& reader,
    WsRole role,
    bool maskOutgoing);

} // namespace deepsuki::qqnt::onebot11
