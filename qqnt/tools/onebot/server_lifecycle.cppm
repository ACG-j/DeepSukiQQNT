module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

export module deepsuki.qqnt.cli.onebot:server_lifecycle;

import std;
import :options;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.onebot11.server;

export namespace deepsuki::qqnt::cli::onebot {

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
