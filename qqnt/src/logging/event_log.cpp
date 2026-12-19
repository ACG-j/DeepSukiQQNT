module;
#include "deepsuki/qqnt/json.hpp"

module deepsuki.qqnt.logging.event_log;
import std;

namespace deepsuki::qqnt::logging {

EventLog::EventLog(std::size_t capacity) : capacity_(capacity) {}

void EventLog::append(std::string_view level, std::string_view message, std::string_view category) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    std::lock_guard lock(mutex_);
    ++sequence_;
    if (capacity_ == 0) { ++dropped_; return; }
    if (items_.size() >= capacity_) { items_.pop_front(); ++dropped_; }
    items_.push_back({ms, sequence_, std::string(level), std::string(category), std::string(message)});
}

nlohmann::json EventLog::snapshot() const {
    std::lock_guard lock(mutex_);
    auto items = nlohmann::json::array();
    for (const auto& entry : items_) {
        items.push_back({{"time", entry.timeMs / 1000}, {"time_ms", entry.timeMs},
                         {"sequence", entry.sequence}, {"level", entry.level}, {"source", "qqnt"},
                         {"category", entry.category}, {"message", entry.message}});
    }
    return {{"items", std::move(items)}, {"capacity", capacity_}, {"dropped", dropped_}};
}

}  // namespace deepsuki::qqnt::logging
