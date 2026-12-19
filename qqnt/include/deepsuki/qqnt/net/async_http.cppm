#ifdef DEEPSUKI_QQNT_MODULES
module;
#else
#include "deepsuki/qqnt/net/http.hpp"
#endif
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstddef>
#include <expected>
#include <functional>
#include <string>
#include <unordered_map>

#ifdef DEEPSUKI_QQNT_MODULES
export module deepsuki.qqnt.net.async_http;
import deepsuki.qqnt.net.http;

export
#endif
namespace deepsuki::qqnt::net {

// One-shot HTTP/1.1 exchange on the caller's EventLoop. Header values are not logged.
void asyncHttp(
    trantor::EventLoop* loop,
    std::string method,
    std::string url,
    std::unordered_map<std::string, std::string> headers,
    std::string body,
    std::size_t maxBodyBytes,
    std::function<void(std::expected<AsyncHttpResponse, std::string>)> callback);

} // namespace deepsuki::qqnt::net
