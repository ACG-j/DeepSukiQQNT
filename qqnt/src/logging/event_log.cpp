#ifdef DEEPSUKI_QQNT_MODULES
module;
#include <nlohmann/json.hpp>

module deepsuki.qqnt.logging.event_log;
import std;
#else
#include "deepsuki/qqnt/logging/event_log.hpp"
#include <chrono>
#endif

namespace deepsuki::qqnt::logging {

EventLog::EventLog(std::size_t capacity) : capacity_(capacity) {}

void EventLog::append(std::string_view level, std::string_view message, std::string_view category) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    std::lock_guard lock(mutex_);
    ++sequence_;
    if (capacity_ == 0) { ++dropped_; return; }
    if (items_.size() >= capacity_) { items_.pop_front(); ++dropped_; }
    items_.push_back({{"time", ms / 1000}, {"time_ms", ms}, {"sequence", sequence_},
                      {"level", level}, {"source", "qqnt"}, {"category", category}, {"message", message}});
}

nlohmann::json EventLog::snapshot() const {
    std::lock_guard lock(mutex_);
    return {{"items", items_}, {"capacity", capacity_}, {"dropped", dropped_}};
}

}  // namespace deepsuki::qqnt::logging
