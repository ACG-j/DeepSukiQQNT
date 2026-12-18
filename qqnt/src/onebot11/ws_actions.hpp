#pragma once

#include "deepsuki/qqnt/net/http_ws_util.hpp"

namespace deepsuki::qqnt::onebot11 {

class ActionRouter;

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
