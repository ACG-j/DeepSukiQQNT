module;
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.action_ptt_trans;
import std;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

class PttTransActions : public std::enable_shared_from_this<PttTransActions> {
public:
    explicit PttTransActions(std::shared_ptr<runtime::BotClient> client);
    ~PttTransActions();

    void start();
    void stop();
    void fetchPttText(const nlohmann::json& params, ActionCompletion finish);

private:
    std::shared_ptr<runtime::BotClient> client_;
    std::mutex mutex_;
    std::uint64_t listenerId_{0};
    std::unordered_map<std::uint64_t, ActionCompletion> pending_;
};

}  // namespace deepsuki::qqnt::onebot11
