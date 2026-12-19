module;
#include <nlohmann/json_fwd.hpp>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>

export module deepsuki.qqnt.logging.event_log;

export namespace deepsuki::qqnt::logging {

// In-memory, bounded event history. Callers must supply sanitized messages.
class EventLog {
public:
    explicit EventLog(std::size_t capacity = 1000);
    void append(std::string_view level, std::string_view message, std::string_view category = "session");
    nlohmann::json snapshot() const;

private:
    struct Entry {
        std::int64_t timeMs;
        std::uint64_t sequence;
        std::string level;
        std::string category;
        std::string message;
    };

    std::size_t capacity_;
    mutable std::mutex mutex_;
    std::deque<Entry> items_;
    std::uint64_t sequence_{0};
    std::uint64_t dropped_{0};
};

}  // namespace deepsuki::qqnt::logging
