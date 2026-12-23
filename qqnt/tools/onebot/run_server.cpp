#include <atomic>
#include <filesystem>
#include <trantor/net/EventLoopThread.h>

#include "options.hpp"
#include "run_server.hpp"
#include "session_startup.hpp"
#include "management_listener.hpp"
#include "console_events.hpp"
#include "process_stop.hpp"
#include "server_lifecycle.hpp"

import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.logging.event_log;

namespace deepsuki::qqnt::cli::onebot {

int runServer(ServerCliOptions& opt, bool consoleTty) {
    auto prepared = prepareSession(opt);
    LoginProgress progress;
    trantor::EventLoopThread loopThread("DeepSukiQQNT");
    loopThread.run();
    trantor::EventLoop* loop = loopThread.getLoop();

    auto botSession = std::make_shared<session::BotSession>(loop, std::move(prepared.config));
    auto botClient = std::make_shared<runtime::BotClient>(botSession);
    if (!opt.keystorePath.empty()) {
        const auto parent = std::filesystem::path(opt.keystorePath).parent_path();
        const auto statePath = (parent.empty() ? std::filesystem::path(".") : parent) / "message_id.state";
        if (auto ok = botClient->messageStore().setStateFile(statePath.string()); !ok) {
            logging::console().warn("message_id", ok.error());
        }
    }
    auto managementLog = std::make_shared<logging::EventLog>();
    botClient->setSukiCommandEnabled(opt.sukiCommand);
    if (opt.autoSaveFlash) {
        std::filesystem::path flashDir;
        if (!opt.flashSaveDir.empty()) {
            flashDir = opt.flashSaveDir;
        } else {
            const auto parent = std::filesystem::path(opt.keystorePath).parent_path();
            flashDir = (parent.empty() ? std::filesystem::path(".") : parent) / "flash_images";
        }
        botClient->setFlashSaveDir(flashDir.string());
    }
    if (!opt.configuredEndpoints) opt.endpoints.push_back({"default", "http_ws", opt.ob11});
    std::vector<std::shared_ptr<onebot11::OneBot11Server>> ob11Servers;
    for (const auto& endpoint : opt.endpoints)
        ob11Servers.push_back(std::make_shared<onebot11::OneBot11Server>(loop, botClient, endpoint.server));

    auto management = createManagementListener(loop, opt, botSession, botClient, managementLog);
    if (!management) return management.error();
    auto managementServer = std::move(*management);

    const auto mainListenerId = botClient->addListener(makeConsoleCallbacks(
        opt, consoleTty, bool(managementServer), botSession, botClient, managementLog, progress));
    startServers(loop, opt, ob11Servers, managementServer);
    startLogin(*botSession, opt, prepared.restored, progress.fastLogin);
    waitForStop();
    shutdown(loop, opt, ob11Servers, managementServer, botClient, botSession, mainListenerId);

    // Destroy EventLoop-dependent objects before EventLoopThread shuts down.
    ob11Servers.clear();
    managementServer.reset();
    botClient.reset();
    botSession.reset();

    return exitCode();
}

} // namespace deepsuki::qqnt::cli::onebot
