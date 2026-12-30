module;
#include <cstdint>

module deepsuki.qqnt.onebot11.action_file_download;
import std;
import nlohmann.json;
import deepsuki.qqnt.net.async_http;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {
namespace {

std::string percentDecodeUri(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    while (!raw.empty()) {
        if (raw.front() == '%' && raw.size() >= 3) {
            unsigned byte = 0;
            const auto* end = raw.data() + 3;
            const auto [ptr, ec] = std::from_chars(raw.data() + 1, end, byte, 16);
            if (ec == std::errc{} && ptr == end && byte != 0) {
                out.push_back(static_cast<char>(byte));
                raw.remove_prefix(3);
                continue;
            }
        }
        out.push_back(raw.front());
        raw.remove_prefix(1);
    }
    return out;
}

std::string sanitizeDownloadName(std::string_view raw) {
    const auto slash = raw.find_last_of("/\\");
    std::string_view base = slash == std::string_view::npos ? raw : raw.substr(slash + 1);
    std::string out;
    out.reserve(base.size());
    for (unsigned char ch : base) {
        if (ch < 0x20U || ch == 0x7FU || ch == ':' || ch == '*' || ch == '?' ||
            ch == '"' || ch == '<' || ch == '>' || ch == '|') {
            out.push_back('_');
        } else {
            out.push_back(static_cast<char>(ch));
        }
    }
    if (out.empty() || out == "." || out == "..") {
        return {};
    }
    return out;
}

std::string extractQueryFilename(std::string_view query) {
    while (!query.empty()) {
        const auto amp = query.find('&');
        const auto part = query.substr(0, amp);
        if (amp == std::string_view::npos) query = {};
        else query.remove_prefix(amp + 1);
        const auto eq = part.find('=');
        if (eq == std::string_view::npos) continue;
        const auto key = net::toLowerAscii(part.substr(0, eq));
        if (key == "fname" || key == "filename") {
            auto candidate = sanitizeDownloadName(percentDecodeUri(part.substr(eq + 1)));
            if (!candidate.empty()) return candidate;
        }
    }
    return {};
}

std::unordered_map<std::string, std::string> parseDownloadHeaders(const nlohmann::json& params) {
    std::unordered_map<std::string, std::string> headers;
    if (!params.is_object() || !params.contains("headers")) return headers;
    const auto& raw = params.at("headers");
    if (raw.is_object()) {
        for (auto it = raw.begin(); it != raw.end(); ++it) {
            if (it.value().is_string()) headers[it.key()] = it.value().get<std::string>();
        }
        return headers;
    }
    if (raw.is_array()) {
        for (const auto& item : raw) {
            if (!item.is_string()) continue;
            const std::string line = item.get<std::string>();
            const auto colon = line.find('=');
            const auto sep = line.find(':');
            const auto pos = (sep != std::string::npos) ? sep : colon;
            if (pos == std::string::npos || pos == 0) continue;
            std::string key = line.substr(0, pos);
            std::string val = line.substr(pos + 1);
            while (!val.empty() && (val.front() == ' ' || val.front() == '\t')) val.erase(val.begin());
            headers[std::move(key)] = std::move(val);
        }
    }
    return headers;
}

std::filesystem::path resolveDownloadDir() {
    if (const char* envDir = std::getenv("DEEPSUKI_DOWNLOAD_DIR"); envDir != nullptr && envDir[0] != '\0') {
        return std::filesystem::path(envDir);
    }
    std::error_code ec;
    const std::filesystem::path containerDir("/files");
    if (std::filesystem::exists(containerDir, ec) && std::filesystem::is_directory(containerDir, ec)) {
        return containerDir;
    }
    return std::filesystem::temp_directory_path() / "deepsuki-downloads";
}

std::expected<std::string, std::string> saveDownloadedBytes(
    std::span<const std::uint8_t> bytes,
    std::string fileName) {
    static std::atomic<std::uint64_t> counter{0};
    const auto dir = resolveDownloadDir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return std::unexpected("Failed to create download directory: " + ec.message());
    if (fileName.empty()) {
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        fileName = "file-" + std::to_string(stamp) + "-" + std::to_string(++counter);
    }
    const auto target = dir / fileName;
    const auto tmp = dir / (fileName + ".tmp." + std::to_string(++counter));
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return std::unexpected(std::string("Failed to open temporary download file"));
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            std::filesystem::remove(tmp, ec);
            return std::unexpected(std::string("Failed to write downloaded file"));
        }
    }
    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return std::unexpected("Failed to finalize downloaded file: " + ec.message());
    }
    return target.string();
}

} // namespace

std::string extractContentDispositionFilename(std::string_view header) {
    std::string fallback;
    while (!header.empty()) {
        std::size_t semi = 0;
        bool inQuotes = false;
        for (; semi < header.size(); ++semi) {
            if (header[semi] == '"') inQuotes = !inQuotes;
            else if (header[semi] == ';' && !inQuotes) break;
        }
        const auto part = net::trimAscii(header.substr(0, semi));
        if (semi >= header.size()) header = {};
        else header.remove_prefix(semi + 1);

        const auto eq = part.find('=');
        if (eq == std::string::npos) continue;
        const auto key = net::toLowerAscii(net::trimAscii(std::string_view(part).substr(0, eq)));
        std::string val = net::trimAscii(std::string_view(part).substr(eq + 1));
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
            val = val.substr(1, val.size() - 2);
        }
        if (key == "filename*") {
            std::string_view extVal = val;
            if (const auto quote1 = extVal.find('\''); quote1 != std::string_view::npos) {
                if (const auto quote2 = extVal.find('\'', quote1 + 1); quote2 != std::string_view::npos) {
                    extVal = extVal.substr(quote2 + 1);
                }
            }
            auto cleaned = sanitizeDownloadName(percentDecodeUri(extVal));
            if (!cleaned.empty()) return cleaned;
        } else if (key == "filename" && fallback.empty()) {
            fallback = sanitizeDownloadName(percentDecodeUri(val));
        }
    }
    return fallback;
}

std::string deriveDownloadFilename(std::string_view url, std::string_view contentDisposition) {
    if (!contentDisposition.empty()) {
        auto fromHeader = extractContentDispositionFilename(contentDisposition);
        if (!fromHeader.empty()) return fromHeader;
    }
    std::string_view path = url;
    if (const auto scheme = path.find("://"); scheme != std::string_view::npos) {
        const auto firstSlash = path.find('/', scheme + 3);
        path = firstSlash == std::string_view::npos ? std::string_view{} : path.substr(firstSlash);
    }
    std::string_view query;
    if (const auto hash = path.find('#'); hash != std::string_view::npos) {
        path = path.substr(0, hash);
    }
    if (const auto q = path.find('?'); q != std::string_view::npos) {
        query = path.substr(q + 1);
        path = path.substr(0, q);
    }
    if (!query.empty()) {
        auto fromQuery = extractQueryFilename(query);
        if (!fromQuery.empty()) return fromQuery;
    }
    return sanitizeDownloadName(percentDecodeUri(path));
}

void downloadFile(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::string explicitName = sanitizeDownloadName(getJsonString(params, "name"));
    std::string base64 = getJsonString(params, "base64");
    const std::string url = getJsonString(params, "url");
    if (base64.empty() && url.rfind("base64://", 0) == 0) {
        base64 = url.substr(9);
    }
    if (!base64.empty()) {
        auto bytes = net::decodeResourceBase64(base64);
        if (!bytes.has_value()) { finish(errResp(10002, bytes.error())); return; }
        auto saved = saveDownloadedBytes(*bytes, explicitName);
        if (!saved.has_value()) { finish(errResp(10003, saved.error())); return; }
        finish(okResp({{"file", std::move(*saved)}}));
        return;
    }
    if (url.empty()) {
        finish(errResp(10002, "Missing required parameter 'url' or 'base64'"));
        return;
    }
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
        finish(errResp(10002, "Only http://, https://, and base64 downloads are supported"));
        return;
    }
    if (!client.session() || !client.session()->eventLoop()) {
        finish(errResp(10003, "BotSession event loop is unavailable"));
        return;
    }
    auto headers = parseDownloadHeaders(params);
    net::asyncHttp(
        client.session()->eventLoop(),
        "GET",
        url,
        std::move(headers),
        {},
        net::maxResourceBytes(),
        [finish = std::move(finish), explicitName, url](auto response) mutable {
            if (!response.has_value()) { finish(errResp(10003, response.error())); return; }
            if (response->status < 200 || response->status >= 300) {
                finish(errResp(10003, "download HTTP status " + std::to_string(response->status)));
                return;
            }
            std::string name = explicitName.empty()
                ? deriveDownloadFilename(url, response->contentDisposition)
                : std::move(explicitName);
            const auto bytes = std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(response->body.data()),
                response->body.size());
            auto saved = saveDownloadedBytes(bytes, std::move(name));
            if (!saved.has_value()) { finish(errResp(10003, saved.error())); return; }
            finish(okResp({{"file", std::move(*saved)}}));
        },
        client.session()->httpProxy());
}

} // namespace deepsuki::qqnt::onebot11
