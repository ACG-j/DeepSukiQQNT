module;
#include <cstdint>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.meta_events;
import std;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {
namespace {

nlohmann::json metaEvent(uint64_t selfId, std::string_view type) {
    return {
        {"time", static_cast<int64_t>(std::time(nullptr))},
        {"self_id", selfId},
        {"post_type", "meta_event"},
        {"meta_event_type", type},
    };
}

} // namespace

MetaEvents::MetaEvents(const std::shared_ptr<runtime::BotClient>& client) : client_(client) {}

uint64_t MetaEvents::selfId() const noexcept {
    const auto client = client_.lock();
    const auto session = client ? client->session() : nullptr;
    return session ? session->uin() : 0;
}

nlohmann::json MetaEvents::lifecycle(std::string_view subType) const {
    auto event = metaEvent(selfId(), "lifecycle");
    event["sub_type"] = subType;
    return event;
}

nlohmann::json MetaEvents::heartbeat(uint32_t intervalMs) const {
    const auto client = client_.lock();
    const auto session = client ? client->session() : nullptr;
    const bool online = session && session->isOnline();
    auto event = metaEvent(session ? session->uin() : 0, "heartbeat");
    event["status"] = {{"online", online}, {"good", online}};
    event["interval"] = intervalMs;
    return event;
}

} // namespace deepsuki::qqnt::onebot11
