module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <nlohmann/json_fwd.hpp>
#include <trantor/net/TcpClient.h>
#include <trantor/net/Resolver.h>

export module deepsuki.qqnt.sign.qsign_http;
import deepsuki.qqnt.sign.qsign_types;

export namespace deepsuki::qqnt::sign::detail {

struct Endpoint {
    std::string host;
    std::uint16_t port{80};
    std::string path{"/"};
};

std::optional<Endpoint> parseUrl(const std::string& url);

// Status and decoded body. Instantiate the JSON value only in implementation units.
using HttpJsonResponse = std::pair<int, nlohmann::json>;

using HttpJsonCallback = std::function<void(std::expected<HttpJsonResponse, std::string>)>;

struct HttpRequestState;

// Owns admitted TCP/DNS requests on the loop until deferred completion,
// cancellation or silent shutdown. Queued operations retain shared ownership.
class HttpTransport : public std::enable_shared_from_this<HttpTransport> {
public:
    explicit HttpTransport(trantor::EventLoop* loop, std::string apiKey);
    trantor::EventLoop* const loop;

    SignRequestId enqueuePost(std::string url, std::string body,
                              std::chrono::milliseconds timeout, HttpJsonCallback callback);
    void cancelById(SignRequestId id);
    void cancelAll();
    void shutdown();

private:
    struct Request {
        std::shared_ptr<trantor::TcpClient> client;
        std::shared_ptr<HttpRequestState> state;
        std::shared_ptr<trantor::Resolver> resolver;
    };
    void abortRequest(Request& request, const std::string& reason);
    void postJson(SignRequestId id, const std::string& url, const std::string& body,
                  std::chrono::milliseconds timeout, HttpJsonCallback callback);

    std::string apiKey;
    std::atomic_size_t admitted{0};
    std::atomic<SignRequestId> nextId{1};
    std::vector<Request> clients;
};

} // namespace deepsuki::qqnt::sign::detail
