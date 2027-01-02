export module deepsuki.qqnt.cli.onebot:session_startup;

import std;
import :options;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.session.keystore_file;

export namespace deepsuki::qqnt::cli::onebot {

// Prepared credentials remain on the startup thread until handed to BotSession.
struct PreparedSession {
    session::BotSessionConfig config;
    std::optional<session::KeystoreSnapshot> restored;
};

PreparedSession prepareSession(ServerCliOptions& opt);
void startLogin(session::BotSession& botSession, const ServerCliOptions& opt,
                std::optional<session::KeystoreSnapshot>& restored, std::atomic<bool>& fastLogin);

} // namespace deepsuki::qqnt::cli::onebot
