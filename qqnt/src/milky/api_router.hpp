#pragma once

#include "deepsuki/qqnt/json.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::milky::detail {

// Owned by the server; the router borrows it via a shared_ptr alias of the
// server's existing ownership. Only start/stop change running and historyEpoch.
// Pending history callbacks keep weak aliases, so stop/restart invalidates them
// without extending the server lifetime.
struct ApiContext {
    std::shared_ptr<runtime::BotClient> client;
    std::atomic<bool> running{false};
    std::atomic<uint64_t> historyEpoch{0};
};

void dispatchApi(const std::shared_ptr<ApiContext>& context,
                 const std::string& name, const nlohmann::json& req,
                 std::function<void(nlohmann::json)> reply);

} // namespace deepsuki::qqnt::milky::detail
