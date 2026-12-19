#pragma once

#include <atomic>
#include <memory>
#include <string>

import deepsuki.qqnt.logging.event_log;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.runtime.bot_client;

namespace deepsuki::qqnt::cli::onebot {

struct ServerCliOptions;

// Owned by the server runner and borrowed by its listener until shutdown.
struct LoginProgress {
    std::atomic<bool> fastLogin{false};
    std::atomic<int> refreshCount{0};
};

runtime::BotClientCallbacks makeConsoleCallbacks(
    const ServerCliOptions& opt, bool consoleTty, bool managed,
    const std::shared_ptr<session::BotSession>& botSession,
    const std::shared_ptr<runtime::BotClient>& botClient,
    const std::shared_ptr<logging::EventLog>& managementLog,
    LoginProgress& progress);

} // namespace deepsuki::qqnt::cli::onebot
