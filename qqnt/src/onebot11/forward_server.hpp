#pragma once

#include "meta_events.hpp"
#include "ws_actions.hpp"

#include <trantor/net/TcpServer.h>

#include <atomic>
#include <mutex>
#include <unordered_map>

namespace deepsuki::qqnt::onebot11 {

struct OneBot11Config;

// Owns both listeners (or the shared one) and their upgraded connections.
class ForwardServer : public std::enable_shared_from_this<ForwardServer> {
public:
    ForwardServer(trantor::EventLoop* loop, std::shared_ptr<const OneBot11Config> config,
                  std::shared_ptr<ActionRouter> actions, MetaEvents meta);

    void start();
    void closeWebSockets();
    void stopListeners();
    void broadcast(std::string_view text);
    uint16_t httpPort() const noexcept { return boundHttpPort.load(); }
    uint16_t wsPort() const noexcept { return boundWsPort.load(); }
    size_t wsCount() const noexcept;

private:
    std::unique_ptr<trantor::TcpServer> listen(uint16_t port, bool allowHttp, bool allowWs);
    void receive(const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buffer,
                 bool allowHttp, bool allowWs);

    trantor::EventLoop* loop;
    std::shared_ptr<const OneBot11Config> config;
    std::shared_ptr<ActionRouter> actions;
    MetaEvents meta;
    std::atomic<uint16_t> boundHttpPort{0};
    std::atomic<uint16_t> boundWsPort{0};
    std::unique_ptr<trantor::TcpServer> primaryServer;
    std::unique_ptr<trantor::TcpServer> secondaryWsServer;
    mutable std::mutex wsMutex;
    std::unordered_map<trantor::TcpConnectionPtr, WsRole> wsClients;
};

} // namespace deepsuki::qqnt::onebot11
