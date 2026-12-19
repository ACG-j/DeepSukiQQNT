#pragma once

#include <expected>
#include <memory>

namespace trantor { class EventLoop; }
namespace deepsuki::qqnt {
namespace session { class BotSession; }
namespace runtime { class BotClient; }
namespace logging { class EventLog; }
namespace onebot11 { class OneBot11Server; }
}

namespace deepsuki::qqnt::cli::onebot {

struct ServerCliOptions;

// Empty value means disabled; error is the CLI exit code after logging.
std::expected<std::shared_ptr<onebot11::OneBot11Server>, int> createManagementListener(
    trantor::EventLoop* loop, const ServerCliOptions& opt,
    const std::shared_ptr<session::BotSession>& botSession,
    const std::shared_ptr<runtime::BotClient>& botClient,
    const std::shared_ptr<logging::EventLog>& managementLog);

} // namespace deepsuki::qqnt::cli::onebot
