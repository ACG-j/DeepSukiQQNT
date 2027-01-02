module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

export module deepsuki.qqnt.cli.onebot:management_listener;

import std;
import :options;
import deepsuki.qqnt.logging.event_log;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.onebot11.server;

export namespace deepsuki::qqnt::cli::onebot {

// Empty value means disabled; error is the CLI exit code after logging.
std::expected<std::shared_ptr<onebot11::OneBot11Server>, int> createManagementListener(
    trantor::EventLoop* loop, const ServerCliOptions& opt,
    const std::shared_ptr<session::BotSession>& botSession,
    const std::shared_ptr<runtime::BotClient>& botClient,
    const std::shared_ptr<logging::EventLog>& managementLog);

} // namespace deepsuki::qqnt::cli::onebot
