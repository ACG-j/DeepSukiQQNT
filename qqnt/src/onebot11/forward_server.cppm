module;
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <trantor/net/TcpServer.h>
#include <trantor/net/TcpConnection.h>
#include <trantor/utils/MsgBuffer.h>

export module deepsuki.qqnt.onebot11.forward_server;
import deepsuki.qqnt.onebot11.action_router;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.meta_events;
import deepsuki.qqnt.onebot11.ws_actions;

export namespace deepsuki::qqnt::onebot11 {

// Owns both listeners (or the shared one) and their upgraded connections.
class ForwardServer : public std::enable_shared_from_this<ForwardServer> {
public:
    ForwardServer(trantor::EventLoop* loop, std::shared_ptr<const OneBot11Config> config,
                  std::shared_ptr<ActionRouter> actions, MetaEvents meta);

    void start();
    void closeWebSockets();
    void stopListeners();
    void broadcast(std::string_view text);
    uint16_t httpPort() const noexcept;
    uint16_t wsPort() const noexcept;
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
