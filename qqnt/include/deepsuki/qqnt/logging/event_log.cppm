#ifdef DEEPSUKI_QQNT_MODULES
module;
#endif
#include <nlohmann/json.hpp>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string_view>

#ifdef DEEPSUKI_QQNT_MODULES
export module deepsuki.qqnt.logging.event_log;

export
#endif
namespace deepsuki::qqnt::logging {

// In-memory, bounded event history. Callers must supply sanitized messages.
class EventLog {
public:
    explicit EventLog(std::size_t capacity = 1000);
    void append(std::string_view level, std::string_view message, std::string_view category = "session");
    nlohmann::json snapshot() const;

private:
    std::size_t capacity_;
    mutable std::mutex mutex_;
    std::deque<nlohmann::json> items_;
    std::uint64_t sequence_{0};
    std::uint64_t dropped_{0};
};

}  // namespace deepsuki::qqnt::logging
