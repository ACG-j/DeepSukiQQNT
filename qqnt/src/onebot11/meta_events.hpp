#pragma once

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <memory>
#include <string_view>

namespace deepsuki::qqnt::runtime {
class BotClient;
}

namespace deepsuki::qqnt::onebot11 {

// Transports need the current identity, but must not own the bot session.
class MetaEvents {
public:
    explicit MetaEvents(const std::shared_ptr<runtime::BotClient>& client) : client_(client) {}

    uint64_t selfId() const noexcept;
    nlohmann::json lifecycle(std::string_view subType) const;
    nlohmann::json heartbeat(uint32_t intervalMs) const;

private:
    std::weak_ptr<const runtime::BotClient> client_;
};

} // namespace deepsuki::qqnt::onebot11
