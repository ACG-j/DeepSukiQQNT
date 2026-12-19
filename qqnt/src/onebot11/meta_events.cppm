module;
#include <cstdint>
#include <memory>
#include <string_view>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.meta_events;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::onebot11 {

// Transports need the current identity, but must not own the bot session.
class MetaEvents {
public:
    explicit MetaEvents(const std::shared_ptr<runtime::BotClient>& client);

    uint64_t selfId() const noexcept;
    nlohmann::json lifecycle(std::string_view subType) const;
    nlohmann::json heartbeat(uint32_t intervalMs) const;

private:
    std::weak_ptr<const runtime::BotClient> client_;
};

} // namespace deepsuki::qqnt::onebot11
