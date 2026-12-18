#pragma once

#include "action_response.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

// Owned by the router; pending group history callbacks hold a weak reference.
class GroupHistoryActions : public std::enable_shared_from_this<GroupHistoryActions> {
public:
    GroupHistoryActions(
        std::shared_ptr<runtime::BotClient> client,
        std::string postFormat);

    void getGroupHistory(
        const nlohmann::json& params,
        ActionCompletion finish);
    void cancel();

private:
    std::shared_ptr<runtime::BotClient> client_;
    std::string postFormat_;
    std::atomic<uint64_t> epoch_{0};
};

void getFriendHistory(
    runtime::BotClient& client,
    const nlohmann::json& params,
    const std::string& postFormat,
    ActionCompletion finish);

} // namespace deepsuki::qqnt::onebot11
