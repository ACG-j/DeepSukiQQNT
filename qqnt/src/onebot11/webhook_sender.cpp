module;
#include <atomic>
#include <cstdint>
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"

module deepsuki.qqnt.onebot11.webhook_sender;
import std;
import mcpplibs.mwrap.openssl;
import deepsuki.qqnt.net.async_http;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.onebot11.config;
using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::onebot11 {

namespace {

std::string computeHmacSha1Hex(std::string_view key, std::string_view message) {
    std::array<uint8_t, EVP_MAX_MD_SIZE> mac{};
    unsigned int macLen = 0;
    HMAC(
        EVP_sha1(),
        key.data(),
        static_cast<int>(key.size()),
        reinterpret_cast<const unsigned char*>(message.data()),
        message.size(),
        mac.data(),
        &macLen);

    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(macLen * 2);
    for (unsigned int i = 0; i < macLen; ++i) {
        out.push_back(kHex[(mac[i] >> 4) & 0x0FU]);
        out.push_back(kHex[mac[i] & 0x0FU]);
    }
    return out;
}

} // namespace

void WebhookSender::post(trantor::EventLoop* loop, const OneBot11Config& config, uint64_t selfId,
                         const std::string& body) {
    for (const auto& url : config.httpPostUrls) {
        if (active->fetch_add(1) >= 128) {
            active->fetch_sub(1);
            continue;
        }
        std::unordered_map<std::string, std::string> headers{
            {"Content-Type", "application/json"}, {"X-Self-ID", std::to_string(selfId)}};
        if (!config.accessToken.empty()) headers["Authorization"] = "Bearer " + config.accessToken;
        if (!config.webhookSecret.empty()) {
            headers["X-Signature"] = "sha1=" + computeHmacSha1Hex(config.webhookSecret, body);
        }
        net::asyncHttp(loop, "POST", url, std::move(headers), body, 65536,
                       [count = active](auto) { count->fetch_sub(1); });
    }
}

} // namespace deepsuki::qqnt::onebot11
