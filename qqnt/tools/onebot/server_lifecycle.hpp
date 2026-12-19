#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace trantor { class EventLoop; }
namespace deepsuki::qqnt {
namespace onebot11 { class OneBot11Server; }
namespace session { class BotSession; }
namespace runtime { class BotClient; }
}

namespace deepsuki::qqnt::cli::onebot {

struct ServerCliOptions;
using Servers = std::vector<std::shared_ptr<onebot11::OneBot11Server>>;

void startServers(trantor::EventLoop* loop, const ServerCliOptions& opt,
                  const Servers& ob11Servers,
                  const std::shared_ptr<onebot11::OneBot11Server>& managementServer);
void shutdown(trantor::EventLoop* loop, const ServerCliOptions& opt,
              const Servers& ob11Servers,
              const std::shared_ptr<onebot11::OneBot11Server>& managementServer,
              const std::shared_ptr<runtime::BotClient>& botClient,
              const std::shared_ptr<session::BotSession>& botSession,
              std::uint64_t mainListenerId);

} // namespace deepsuki::qqnt::cli::onebot
