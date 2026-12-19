#pragma once

#include "deepsuki/qqnt/session/bot_session.hpp"
#include "deepsuki/qqnt/session/keystore_file.hpp"

#include <atomic>
#include <optional>

namespace deepsuki::qqnt::cli::onebot {

struct ServerCliOptions;

// Prepared credentials remain on the startup thread until handed to BotSession.
struct PreparedSession {
    session::BotSessionConfig config;
    std::optional<session::KeystoreSnapshot> restored;
};

PreparedSession prepareSession(ServerCliOptions& opt);
void startLogin(session::BotSession& botSession, const ServerCliOptions& opt,
                std::optional<session::KeystoreSnapshot>& restored, std::atomic<bool>& fastLogin);

} // namespace deepsuki::qqnt::cli::onebot
