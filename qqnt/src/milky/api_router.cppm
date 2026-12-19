module;
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.milky.api_router;
import deepsuki.qqnt.runtime.bot_client;

export namespace deepsuki::qqnt::milky::detail {

// The server owns this context. Only the event loop starts and stops it.
struct ApiContext {
    explicit ApiContext(std::shared_ptr<runtime::BotClient> bot);
    std::shared_ptr<runtime::BotClient> client;

    [[nodiscard]] bool start();
    [[nodiscard]] bool stop();
    [[nodiscard]] bool running() const noexcept;

private:
    friend class HistoryRequest;
    std::atomic<bool> running_{false};
    std::atomic<std::uint64_t> historyEpoch_{0};
};

// A history lookup can span two callbacks. Neither may retain the server or
// deliver a response to a different run of the same server.
class HistoryRequest {
public:
    explicit HistoryRequest(const std::shared_ptr<ApiContext>& context);
    [[nodiscard]] std::shared_ptr<ApiContext> lock() const;

private:
    std::weak_ptr<ApiContext> context_;
    std::uint64_t epoch_;
};

void dispatchApi(const std::shared_ptr<ApiContext>& context,
                 const std::string& name, const nlohmann::json& req,
                 std::function<void(nlohmann::json)> reply);

} // namespace deepsuki::qqnt::milky::detail
