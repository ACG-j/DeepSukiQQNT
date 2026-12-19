module;
#include <nlohmann/json.hpp>

module deepsuki.qqnt.sign.qsign_protocol;
import std;
import deepsuki.qqnt.sign.qsign_types;
import deepsuki.qqnt.sign.qsign_http;

namespace deepsuki::qqnt::sign::detail {
namespace {

std::string toHex(std::span<const std::uint8_t> data) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(data.size() * 2);
    for (const std::uint8_t b : data) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

int hexNibble(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

std::vector<std::uint8_t> unhex(std::string_view hex) {
    if (hex.size() % 2 != 0) {
        return {};
    }
    std::vector<std::uint8_t> out;
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
        const int hi = hexNibble(hex[i]);
        const int lo = hexNibble(hex[i + 1]);
        if (hi < 0 || lo < 0) {
            return {};
        }
        out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
    }
    return out;
}

std::vector<SecurityChannelRequest> parseChannelRequestsArray(const nlohmann::json& arr) {
    std::vector<SecurityChannelRequest> out;
    if (!arr.is_array()) {
        return out;
    }
    for (const auto& item : arr) {
        if (!item.is_object()) continue;
        if (!item.contains("id") || !item.contains("cmd") || !item["cmd"].is_string()) continue;
        std::uint64_t id = 0;
        if (item["id"].is_number_unsigned()) {
            id = item["id"].get<std::uint64_t>();
        } else if (item["id"].is_number_integer() && item["id"].get<std::int64_t>() > 0) {
            id = static_cast<std::uint64_t>(item["id"].get<std::int64_t>());
        } else {
            continue;
        }
        SecurityChannelRequest req;
        req.id = id;
        req.command = item["cmd"].get<std::string>();
        if (item.contains("data") && item["data"].is_string()) {
            req.payload = unhex(item["data"].get<std::string>());
        }
        if (!req.command.empty()) {
            out.push_back(std::move(req));
        }
    }
    return out;
}

std::expected<QSignResult, std::string> parseSignResponse(const HttpJsonResponse& http) {
    const auto& [statusCode, body] = http;
    if (statusCode != 200) {
        return std::unexpected("qsign: HTTP request rejected");
    }
    if (!body.is_object()) {
        return std::unexpected("qsign: invalid JSON response");
    }
    const nlohmann::json* value = &body;
    if (body.contains("value") && body["value"].is_object()) {
        value = &body["value"];
    }
    auto readHex = [&](const char* key) -> std::vector<std::uint8_t> {
        if (!value->contains(key) || !(*value)[key].is_string()) {
            return {};
        }
        return unhex((*value)[key].get<std::string>());
    };
    QSignResult result;
    result.sign = readHex("sign");
    result.token = readHex("token");
    result.extra = readHex("extra");
    if (body.contains("channel_requests")) {
        result.channelRequests = parseChannelRequestsArray(body["channel_requests"]);
    }
    if (result.sign.empty() && result.token.empty() && result.extra.empty()) {
        return std::unexpected("qsign: empty sign payload");
    }
    return result;
}

std::expected<SecurityChannelBatch, std::string> parseChannelResponse(const HttpJsonResponse& http) {
    const auto& [statusCode, body] = http;
    if (statusCode == 404 || statusCode == 405) {
        return SecurityChannelBatch{false, {}};
    }
    if (statusCode != 200) {
        return std::unexpected("qsign: channel HTTP " + std::to_string(statusCode));
    }
    if (!body.is_object()) {
        return std::unexpected("qsign: invalid channel JSON response");
    }
    SecurityChannelBatch batch;
    batch.supported = true;
    if (body.contains("requests")) {
        batch.requests = parseChannelRequestsArray(body["requests"]);
    }
    return batch;
}

} // namespace

std::optional<std::string> deriveChannelUrl(const std::string& signUrl, std::string_view suffix) {
    const auto endpoint = parseUrl(signUrl);
    if (!endpoint) {
        return std::nullopt;
    }
    std::string path = endpoint->path;
    const auto qPos = path.find('?');
    if (qPos != std::string::npos) {
        path.erase(qPos);
    }
    if (path.size() >= 5 && path.compare(path.size() - 5, 5, "/sign") == 0) {
        path.erase(path.size() - 4);
    } else if (path.empty() || path.back() != '/') {
        path.push_back('/');
    }
    path += "channel/";
    path.append(suffix);
    return "http://" + endpoint->host + ":" + std::to_string(endpoint->port) + path;
}

std::string signBody(const std::string& cmd, std::int32_t seq, std::span<const std::uint8_t> src,
                     const std::string& uin, const std::string& machineId, const std::string& qimei) {
    nlohmann::json requestJson{
        {"cmd", cmd},
        {"seq", seq},
        {"src", toHex(src)},
    };
    if (!uin.empty()) requestJson["uin"] = uin;
    if (!machineId.empty()) requestJson["machine_id"] = machineId;
    if (!qimei.empty()) requestJson["qimei"] = qimei;
    return requestJson.dump();
}

std::string sessionBody(const std::string& uin, const std::string& machineId,
                        const std::string& qimei, std::chrono::milliseconds wait) {
    nlohmann::json body{
        {"uin", uin.empty() ? "0" : uin},
        {"wait_ms", std::clamp<long long>(wait.count(), 0, 200)},
    };
    if (!machineId.empty()) body["machine_id"] = machineId;
    if (!qimei.empty()) body["qimei"] = qimei;
    return body.dump();
}

std::string completeBody(const std::string& machineId, std::uint64_t requestId, bool ok,
                         const std::string& cmdOrError, std::span<const std::uint8_t> responsePayload) {
    // Completing the share-key exchange can schedule a second channel request.
    const bool establishedShareKey =
        ok && cmdOrError == "trpc.o3.ecdh_access.EcdhAccess.SsoEstablishShareKey";
    nlohmann::json body{
        {"id", requestId},
        {"ok", ok},
        {"cmd", cmdOrError},
        {"data", toHex(responsePayload)},
        {"wait_ms", establishedShareKey ? 100 : 20},
    };
    if (!machineId.empty()) body["machine_id"] = machineId;
    return body.dump();
}

std::string pollBody(const std::string& machineId, std::chrono::milliseconds wait) {
    nlohmann::json body{
        {"wait_ms", std::clamp<long long>(wait.count(), 0, 200)},
    };
    if (!machineId.empty()) body["machine_id"] = machineId;
    return body.dump();
}

std::string closeBody(const std::string& machineId) {
    nlohmann::json body = nlohmann::json::object();
    if (!machineId.empty()) body["machine_id"] = machineId;
    return body.dump();
}

HttpJsonCallback adaptSignResponse(QSignCallback callback) {
    return [callback = std::move(callback)](
        std::expected<HttpJsonResponse, std::string> resp) mutable {
        if (!callback) return;
        if (!resp) {
            callback(std::unexpected(resp.error()));
            return;
        }
        callback(parseSignResponse(*resp));
    };
}

HttpJsonCallback adaptChannelResponse(SecurityChannelCallback callback) {
    return [callback = std::move(callback)](
        std::expected<HttpJsonResponse, std::string> resp) mutable {
        if (!callback) return;
        if (!resp) {
            callback(std::unexpected(resp.error()));
            return;
        }
        callback(parseChannelResponse(*resp));
    };
}

} // namespace deepsuki::qqnt::sign::detail
