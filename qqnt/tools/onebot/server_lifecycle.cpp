#include <atomic>
#include <chrono>
#include <future>
#include <trantor/net/EventLoop.h>

#include "options.hpp"
#include "server_lifecycle.hpp"
#include "qr_output.hpp"

import deepsuki.qqnt.logging.console_logger;
import deepsuki.qqnt.runtime.bot_client_callbacks;

namespace deepsuki::qqnt::cli::onebot {

void startServers(trantor::EventLoop* loop, const ServerCliOptions& opt,
                  const Servers& ob11Servers,
                  const std::shared_ptr<onebot11::OneBot11Server>& managementServer) {
    // Start OneBot 11 server on the EventLoop thread so ports are bound cleanly before login.
    {
        std::promise<void> started;
        auto done = started.get_future();
        loop->runInLoop([&ob11Servers, &managementServer, &started]() {
            for (auto& server : ob11Servers) server->start();
            if (managementServer) managementServer->start();
            started.set_value();
        });
        done.wait();
    }

    {
        logging::console().info("onebot", "Endpoints configured (pre-login):");
        for (std::size_t i = 0; i < opt.endpoints.size(); ++i) {
            const auto& endpoint = opt.endpoints[i];
            std::string line = "  " + endpoint.name + " (" + endpoint.type + ")";
            if (endpoint.server.enableHttp) {
                line += " HTTP=" + endpoint.server.host + ":" + std::to_string(ob11Servers[i]->httpPort());
            }
            if (endpoint.server.enableWs) {
                line += " WS=" + endpoint.server.host + ":" + std::to_string(ob11Servers[i]->wsPort());
            }
            logging::console().info("onebot", line);
        }
        logging::console().info("onebot", "Press Ctrl+C to stop.");
    }
}

void shutdown(trantor::EventLoop* loop, const ServerCliOptions& opt,
              const Servers& ob11Servers,
              const std::shared_ptr<onebot11::OneBot11Server>& managementServer,
              const std::shared_ptr<runtime::BotClient>& botClient,
              const std::shared_ptr<session::BotSession>& botSession,
              std::uint64_t mainListenerId) {
    logging::console().warn("shutdown", "Stopping OneBot 11 server and logging out...");

    removeQrFileIfNeeded(opt.qrFile, opt.keepQr);
    botClient->removeListener(mainListenerId);

    // Stop OneBot 11 server cleanly on the EventLoop thread.
    {
        std::promise<void> stopped;
        auto done = stopped.get_future();
        loop->runInLoop([&ob11Servers, &managementServer, &stopped]() {
            for (auto& server : ob11Servers) server->stop();
            if (managementServer) managementServer->stop();
            stopped.set_value();
        });
        done.wait();
    }

    // Attempt clean UnRegister if Online before destroying BotSession.
    if (botSession->isOnline()) {
        auto offlineDone = std::make_shared<std::promise<void>>();
        auto offlineFut = offlineDone->get_future();
        auto flag = std::make_shared<std::atomic<bool>>(false);

        runtime::BotClientCallbacks exitCbs;
        exitCbs.onOffline = [offlineDone, flag](std::string, std::string, std::string) {
            if (!flag->exchange(true)) {
                offlineDone->set_value();
            }
        };
        const auto lid = botClient->addListener(std::move(exitCbs));
        botSession->logout();
        (void)offlineFut.wait_for(std::chrono::seconds{2});
        botClient->removeListener(lid);
    } else {
        botSession->cancel();
    }
}

} // namespace deepsuki::qqnt::cli::onebot
