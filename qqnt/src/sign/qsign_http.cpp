module;
#include <atomic>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoop.h>
#include <trantor/net/InetAddress.h>
#include <trantor/net/Resolver.h>
#include <trantor/net/TcpClient.h>
#include <trantor/net/TcpConnection.h>
#include <trantor/utils/MsgBuffer.h>

module deepsuki.qqnt.sign.qsign_http;
import std;
import deepsuki.qqnt.sign.qsign_types;

namespace deepsuki::qqnt::sign::detail {

std::optional<Endpoint> parseUrl(const std::string& url) {
    constexpr std::string_view kScheme = "http://";
    if (url.rfind(kScheme, 0) != 0) {
        return std::nullopt;
    }
    std::string rest = url.substr(kScheme.size());
    const auto slash = rest.find('/');
    std::string authority = slash == std::string::npos ? rest : rest.substr(0, slash);
    std::string path = slash == std::string::npos ? "/" : rest.substr(slash);
    std::uint16_t port = 80;
    std::string host = authority;
    const auto colon = authority.rfind(':');
    if (colon != std::string::npos) {
        host = authority.substr(0, colon);
        try {
            std::size_t consumed = 0;
            const std::string portText = authority.substr(colon + 1);
            const auto parsed = std::stoul(portText, &consumed);
            if (consumed != portText.size() || parsed == 0 || parsed > 65535) {
                return std::nullopt;
            }
            port = static_cast<std::uint16_t>(parsed);
        } catch (...) {
            return std::nullopt;
        }
    }
    if (host.empty() || host.find_first_of("\r\n \t") != std::string::npos ||
        path.find_first_of("\r\n") != std::string::npos) {
        return std::nullopt;
    }
    return Endpoint{std::move(host), port, std::move(path)};
}

struct HttpRequestState {
    SignRequestId id{0};
    trantor::EventLoop* loop{nullptr};
    std::string buffer;
    HttpJsonCallback callback;
    bool done{false};
    bool haveHeaders{false};
    int statusCode{0};
    std::size_t bodyOffset{0};
    std::size_t contentLength{0};
    bool haveContentLength{false};
    bool hasTimer{false};
    trantor::TimerId timerId{0};
    std::function<void()> onDone;
};

namespace {

constexpr std::size_t kMaxResponseSize = 4 * 1024 * 1024;
constexpr std::size_t kMaxPendingRequests = 64;

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

void finish(HttpRequestState& state, std::expected<HttpJsonResponse, std::string> result) {
    if (state.done) {
        return;
    }
    state.done = true;
    if (state.hasTimer && state.loop) {
        state.loop->invalidateTimer(state.timerId);
        state.hasTimer = false;
    }
    auto onDone = std::move(state.onDone);
    if (onDone) onDone();
    auto callback = std::move(state.callback);
    if (callback) callback(std::move(result));
}

int parseHttpStatusCode(std::string_view statusLine) {
    if (!statusLine.starts_with("HTTP/")) {
        return 0;
    }
    const auto sp = statusLine.find(' ');
    if (sp == std::string_view::npos) {
        return 0;
    }
    int code = 0;
    size_t i = sp + 1;
    while (i < statusLine.size() && statusLine[i] == ' ') ++i;
    size_t digits = 0;
    while (i < statusLine.size() && statusLine[i] >= '0' && statusLine[i] <= '9' && digits < 3) {
        code = code * 10 + (statusLine[i] - '0');
        ++i;
        ++digits;
    }
    if (digits != 3) {
        return 0;
    }
    if (i < statusLine.size() && statusLine[i] != ' ' && statusLine[i] != '\r') {
        return 0;
    }
    return code;
}

void finishFromHttpBody(HttpRequestState& state, std::string_view body) {
    if (state.statusCode != 200) {
        finish(state, HttpJsonResponse{state.statusCode, {}});
        return;
    }
    const auto parsed = nlohmann::json::parse(body, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        finish(state, std::unexpected("qsign: invalid JSON response"));
        return;
    }
    finish(state, HttpJsonResponse{state.statusCode, parsed});
}

bool tryFinishFromBuffer(HttpRequestState& state, bool closing) {
    if (!state.haveHeaders) {
        const auto headerEnd = state.buffer.find("\r\n\r\n");
        if (headerEnd == std::string::npos) {
            if (closing) {
                finish(state, std::unexpected("qsign: incomplete HTTP response"));
                return true;
            }
            return false;
        }
        state.haveHeaders = true;
        state.bodyOffset = headerEnd + 4;

        const auto statusLine = state.buffer.substr(0, state.buffer.find("\r\n"));
        state.statusCode = parseHttpStatusCode(statusLine);
        if (state.statusCode == 0) {
            finish(state, std::unexpected("qsign: invalid HTTP status"));
            return true;
        }
        if (state.statusCode != 200) {
            finish(state, HttpJsonResponse{state.statusCode, {}});
            return true;
        }
        const auto headers = lowerCopy(state.buffer.substr(0, headerEnd));
        const auto clPos = headers.find("content-length:");
        if (clPos != std::string::npos) {
            const auto valueStart = clPos + std::string_view("content-length:").size();
            try {
                state.contentLength = static_cast<std::size_t>(
                    std::stoul(state.buffer.substr(valueStart)));
                if (state.contentLength > kMaxResponseSize) {
                    finish(state, std::unexpected("qsign: response too large"));
                    return true;
                }
                state.haveContentLength = true;
            } catch (...) {
                finish(state, std::unexpected("qsign: bad Content-Length"));
                return true;
            }
        }
    }

    const std::size_t bodySize = state.buffer.size() - state.bodyOffset;
    if (state.haveContentLength && bodySize >= state.contentLength) {
        finishFromHttpBody(
            state, std::string_view(state.buffer).substr(state.bodyOffset, state.contentLength));
        return true;
    }
    if (!state.haveContentLength && closing) {
        finishFromHttpBody(state, std::string_view(state.buffer).substr(state.bodyOffset));
        return true;
    }
    if (closing) {
        finish(state, std::unexpected("qsign: incomplete HTTP response"));
        return true;
    }
    return false;
}

} // namespace

HttpTransport::HttpTransport(trantor::EventLoop* loop, std::string apiKey)
    : loop(loop), apiKey(std::move(apiKey)) {}

void HttpTransport::abortRequest(Request& request, const std::string& reason) {
    if (request.state && !request.state->done) {
        if (request.client) {
            request.client->stop();
            request.client->disconnect();
        }
        request.resolver.reset();
        finish(*request.state, std::unexpected(reason));
    }
}

void HttpTransport::cancelById(SignRequestId id) {
    for (auto& request : clients) {
        if (request.state && request.state->id == id) {
            abortRequest(request, "qsign: cancelled");
            break;
        }
    }
}

void HttpTransport::cancelAll() {
    auto current = clients;
    for (auto& request : current) {
        abortRequest(request, "qsign: cancelled");
    }
}

void HttpTransport::shutdown() {
    for (auto& request : clients) {
        if (request.state) {
            if (request.state->hasTimer && request.state->loop) {
                request.state->loop->invalidateTimer(request.state->timerId);
                request.state->hasTimer = false;
            }
            request.state->done = true;
            request.state->callback = {};
            request.state->onDone = {};
        }
        if (request.client) {
            request.client->stop();
            request.client->disconnect();
        }
        request.resolver.reset();
    }
    clients.clear();
}

void HttpTransport::postJson(SignRequestId id, const std::string& url, const std::string& body,
              std::chrono::milliseconds timeout, HttpJsonCallback callback) {
    const auto endpoint = parseUrl(url);
    if (!endpoint) {
        callback(std::unexpected("qsign: invalid sign URL"));
        return;
    }
    if (apiKey.size() > 512 || !std::all_of(apiKey.begin(), apiKey.end(), [](unsigned char c) { return c >= 0x21 && c <= 0x7e; })) {
        callback(std::unexpected("qsign: invalid API key"));
        return;
    }
    const std::string authorization = apiKey.empty() ? "" : "Authorization: Bearer " + apiKey + "\r\n";
    const std::string request =
        "POST " + endpoint->path + " HTTP/1.1\r\nHost: " + endpoint->host + ":" +
        std::to_string(endpoint->port) +
        "\r\nContent-Type: application/json\r\nAccept: application/json\r\n" + authorization +
        "Content-Length: " + std::to_string(body.size()) +
        "\r\nConnection: close\r\n\r\n" + body;

    auto state = std::make_shared<HttpRequestState>();
    state->id = id;
    state->loop = loop;
    state->callback = std::move(callback);
    const std::weak_ptr<HttpTransport> weak = shared_from_this();
    state->onDone = [weak, loop = loop] {
        // Defer erasing TcpClient until its current callback has returned.
        loop->queueInLoop([weak] {
            if (auto impl = weak.lock()) {
                std::erase_if(impl->clients,
                              [](const Request& req) { return req.state->done; });
            }
        });
    };

    if (timeout.count() > 0) {
        const double seconds = static_cast<double>(timeout.count()) / 1000.0;
        state->hasTimer = true;
        state->timerId = loop->runAfter(seconds, [weak, id] {
            if (auto impl = weak.lock()) {
                for (auto& entry : impl->clients) {
                    if (entry.state && entry.state->id == id && !entry.state->done) {
                        impl->abortRequest(entry, "qsign: timeout");
                        break;
                    }
                }
            }
        });
    }

    clients.push_back({{}, state, {}});
    auto connect = [weak, state, request](const trantor::InetAddress& address) {
        auto impl = weak.lock();
        if (!impl || state->done) return;
        auto item = std::find_if(impl->clients.begin(), impl->clients.end(),
                                 [&](const Request& entry) { return entry.state == state; });
        if (item == impl->clients.end()) return;
        auto client = std::make_shared<trantor::TcpClient>(impl->loop, address, "qsign");
        client->setConnectionCallback(
            [request, state](const trantor::TcpConnectionPtr& conn) {
                if (state->done) {
                    if (conn->connected()) conn->forceClose();
                    return;
                }
                if (conn->connected()) conn->send(request);
                else tryFinishFromBuffer(*state, true);
            });
        client->setConnectionErrorCallback([state]() {
            finish(*state, std::unexpected("qsign: connection failed"));
        });
        client->setMessageCallback(
            [state](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
                if (state->done) {
                    buf->retrieveAll();
                    return;
                }
                const std::size_t n = buf->readableBytes();
                if (n > kMaxResponseSize || state->buffer.size() > kMaxResponseSize - n) {
                    buf->retrieve(n);
                    finish(*state, std::unexpected("qsign: response too large"));
                    conn->shutdown();
                    return;
                }
                state->buffer.append(buf->peek(), n);
                buf->retrieve(n);
                if (tryFinishFromBuffer(*state, false)) conn->shutdown();
            });
        item->client = client;
        client->connect();
    };
    const trantor::InetAddress numeric(endpoint->host, endpoint->port,
                                        endpoint->host.find(':') != std::string::npos);
    if (!numeric.isUnspecified()) {
        connect(numeric);
        return;
    }
    auto resolver = trantor::Resolver::newResolver(loop, 10);
    if (!resolver) {
        finish(*state, std::unexpected("qsign: DNS resolver unavailable"));
        return;
    }
    clients.back().resolver = resolver;
    resolver->resolve(endpoint->host, trantor::Resolver::ResolverResultsCallback(
        [weak, state, connect, port = endpoint->port](
            const std::vector<trantor::InetAddress>& addresses) {
            if (!weak.lock() || state->done) return;
            const trantor::InetAddress* selected = nullptr;
            for (const auto& address : addresses) {
                if (!address.isUnspecified() && (!selected || !address.isIpV6())) {
                    selected = &address;
                    if (!address.isIpV6()) break;
                }
            }
            if (!selected) {
                finish(*state, std::unexpected("qsign: DNS resolution failed"));
                return;
            }
            connect(trantor::InetAddress(selected->toIp(), port, selected->isIpV6()));
        }));
}

SignRequestId HttpTransport::enqueuePost(std::string url, std::string body,
                          std::chrono::milliseconds timeout,
                          HttpJsonCallback callback) {
    std::size_t pending = admitted.load(std::memory_order_relaxed);
    do {
        if (pending >= kMaxPendingRequests) {
            loop->runInLoop([callback = std::move(callback)]() mutable {
                if (callback) callback(std::unexpected("qsign: too many pending requests"));
            });
            return 0;
        }
    } while (!admitted.compare_exchange_weak(
        pending, pending + 1, std::memory_order_relaxed));

    const SignRequestId id = nextId.fetch_add(1, std::memory_order_relaxed);
    const std::weak_ptr<HttpTransport> weak = shared_from_this();
    auto complete = [weak, callback = std::move(callback)](
                        std::expected<HttpJsonResponse, std::string> result) mutable {
        if (auto current = weak.lock()) {
            current->admitted.fetch_sub(1, std::memory_order_relaxed);
        }
        if (callback) callback(std::move(result));
    };
    auto self = shared_from_this();
    loop->runInLoop([self, id, url = std::move(url), body = std::move(body),
                     timeout, complete = std::move(complete)]() mutable {
        self->postJson(id, url, body, timeout, std::move(complete));
    });
    return id;
}

} // namespace deepsuki::qqnt::sign::detail
