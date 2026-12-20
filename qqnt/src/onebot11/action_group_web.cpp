module;
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_group_web;
import std;
import deepsuki.qqnt.net.async_http;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.qzone;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {
namespace {

constexpr std::size_t kMaxWebBodyBytes = 4U * 1024U * 1024U;

std::string buildQunCookieHeader(std::uint64_t selfUin, const std::string& pskey) {
    const std::string uin = "o" + std::to_string(selfUin);
    return "uin=" + uin + "; p_uin=" + uin + "; p_skey=" + pskey;
}

std::string unescapeBasicHtml(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '&') {
            out.push_back(text[i]);
            continue;
        }
        const auto semi = text.find(';', i);
        if (semi == std::string_view::npos || semi - i > 10) {
            out.push_back(text[i]);
            continue;
        }
        const auto ent = text.substr(i, semi - i + 1);
        if (ent == "&amp;") out.push_back('&');
        else if (ent == "&lt;") out.push_back('<');
        else if (ent == "&gt;") out.push_back('>');
        else if (ent == "&quot;") out.push_back('"');
        else if (ent == "&#39;" || ent == "&apos;") out.push_back('\'');
        else if (ent == "&nbsp;") out.push_back(' ');
        else {
            out.append(ent);
        }
        i = semi;
    }
    return out;
}

void appendNoticeArray(const nlohmann::json& src, nlohmann::json& dst) {
    if (!src.is_array()) return;
    for (const auto& feed : src) {
        if (!feed.is_object()) continue;
        std::string text;
        nlohmann::json images = nlohmann::json::array();
        if (feed.contains("msg") && feed.at("msg").is_object()) {
            const auto& msg = feed.at("msg");
            if (msg.contains("text") && msg.at("text").is_string()) {
                text = unescapeBasicHtml(msg.at("text").get<std::string>());
            }
            if (msg.contains("pics") && msg.at("pics").is_array()) {
                for (const auto& pic : msg.at("pics")) {
                    if (!pic.is_object() || !pic.contains("id") || !pic.at("id").is_string()) continue;
                    const std::string id = pic.at("id").get<std::string>();
                    images.push_back({
                        {"id", id},
                        {"height", pic.value("h", "")},
                        {"width", pic.value("w", "")},
                    });
                }
            }
        }
        dst.push_back({
            {"notice_id", feed.value("notice_id", "")},
            {"sender_id", feed.value("u", 0ULL)},
            {"publish_time", feed.value("pubt", 0ULL)},
            {"message", {{"text", std::move(text)}, {"images", std::move(images)}}},
        });
    }
}

nlohmann::json mapHonorList(const nlohmann::json& list) {
    nlohmann::json out = nlohmann::json::array();
    if (!list.is_array()) return out;
    for (const auto& item : list) {
        if (!item.is_object()) continue;
        out.push_back({
            {"user_id", item.value("uin", 0ULL)},
            {"nickname", item.value("name", "")},
            {"avatar", item.value("avatar", "")},
            {"description", item.value("desc", "")},
        });
    }
    return out;
}

std::optional<int> honorTypeCode(std::string_view type) {
    if (type == "talkative") return 1;
    if (type == "performer") return 2;
    if (type == "legend") return 3;
    if (type == "strong_newbie") return 5;
    if (type == "emotion") return 6;
    return std::nullopt;
}

template <typename Fn>
void withQunCredentials(runtime::BotClient& client, ActionCompletion& finish, Fn&& onReady) {
    if (!client.session() || !client.session()->isOnline() || !client.session()->eventLoop()) {
        finish(errResp(10003, "BotSession is not online"));
        return;
    }
    const auto selfUin = client.session()->uin();
    auto* loop = client.session()->eventLoop();
    client.fetchCookies(
        {"qun.qq.com"},
        [finish = std::move(finish), selfUin, loop, onReady = std::forward<Fn>(onReady)](auto cookies) mutable {
            if (!cookies.has_value()) {
                finish(errResp(10003, cookies.error()));
                return;
            }
            const auto it = cookies->find("qun.qq.com");
            if (it == cookies->end() || it->second.empty()) {
                finish(errResp(10003, "qun.qq.com p_skey cookie was not returned"));
                return;
            }
            const std::string& pskey = it->second;
            const auto bkn = protocol::qzoneGtk(pskey);
            onReady(loop, buildQunCookieHeader(selfUin, pskey), bkn, std::move(finish));
        });
}

}  // namespace

std::string urlEncodeForm(std::string_view input) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(input.size() * 3 / 2);
    for (unsigned char ch : input) {
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
            ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            out.push_back(static_cast<char>(ch));
        } else {
            out.push_back('%');
            out.push_back(kHex[(ch >> 4) & 0x0FU]);
            out.push_back(kHex[ch & 0x0FU]);
        }
    }
    return out;
}

std::string extractInitialStateJson(std::string_view html) {
    constexpr std::string_view kMarker = "window.__INITIAL_STATE__";
    const auto markerPos = html.find(kMarker);
    if (markerPos == std::string_view::npos) return {};
    const auto start = html.find('{', markerPos + kMarker.size());
    if (start == std::string_view::npos) return {};
    int depth = 0;
    bool inString = false;
    bool escaped = false;
    for (std::size_t i = start; i < html.size(); ++i) {
        const char ch = html[i];
        if (inString) {
            if (escaped) escaped = false;
            else if (ch == '\\') escaped = true;
            else if (ch == '"') inString = false;
            continue;
        }
        if (ch == '"') inString = true;
        else if (ch == '{') ++depth;
        else if (ch == '}' && --depth == 0) {
            return std::string(html.substr(start, i - start + 1));
        }
    }
    return {};
}

std::expected<nlohmann::json, std::string> parseGroupNoticeJson(const nlohmann::json& root) {
    if (!root.is_object()) return std::unexpected(std::string("Invalid group notice response"));
    if (const int ec = root.value("ec", 0); ec != 0) {
        return std::unexpected("Group notice request rejected (ec=" + std::to_string(ec) + ")");
    }
    nlohmann::json notices = nlohmann::json::array();
    if (root.contains("inst")) appendNoticeArray(root.at("inst"), notices);
    if (root.contains("feeds")) appendNoticeArray(root.at("feeds"), notices);
    return notices;
}

std::expected<nlohmann::json, std::string> parseGroupHonorHtml(
    std::uint64_t groupId,
    std::string_view type,
    std::string_view html) {
    const std::string jsonText = extractInitialStateJson(html);
    if (jsonText.empty()) {
        return std::unexpected(std::string("Group honor page did not contain __INITIAL_STATE__"));
    }
    const auto state = nlohmann::json::parse(jsonText, nullptr, false);
    if (!state.is_object()) {
        return std::unexpected(std::string("Failed to parse group honor __INITIAL_STATE__ JSON"));
    }
    nlohmann::json data = {{"group_id", groupId}};
    const bool all = type == "all";
    if (all || type == "talkative") {
        if (state.contains("currentTalkative") && state.at("currentTalkative").is_object()) {
            const auto& ct = state.at("currentTalkative");
            data["current_talkative"] = {
                {"user_id", ct.value("uin", 0ULL)},
                {"nickname", ct.value("nick", "")},
                {"avatar", ct.value("avatar", "")},
                {"day_count", ct.value("day_count", 0U)},
            };
        } else if (state.contains("talkativeList") && state.at("talkativeList").is_array() &&
                   !state.at("talkativeList").empty()) {
            const auto& first = state.at("talkativeList").front();
            data["current_talkative"] = {
                {"user_id", first.value("uin", 0ULL)},
                {"nickname", first.value("name", "")},
                {"avatar", first.value("avatar", "")},
                {"day_count", first.value("day_count", 0U)},
            };
        }
        data["talkative_list"] = state.contains("talkativeList")
                                     ? mapHonorList(state.at("talkativeList"))
                                     : nlohmann::json::array();
    }
    if (all || type == "performer") {
        data["performer_list"] = state.contains("actorList")
                                     ? mapHonorList(state.at("actorList"))
                                     : nlohmann::json::array();
    }
    if (all || type == "legend") {
        data["legend_list"] = state.contains("legendList")
                                  ? mapHonorList(state.at("legendList"))
                                  : nlohmann::json::array();
    }
    if (all || type == "strong_newbie") {
        data["strong_newbie_list"] = state.contains("strongnewbieList")
                                         ? mapHonorList(state.at("strongnewbieList"))
                                         : nlohmann::json::array();
    }
    if (all || type == "emotion") {
        data["emotion_list"] = state.contains("emotionList")
                                   ? mapHonorList(state.at("emotionList"))
                                   : nlohmann::json::array();
    }
    return data;
}

void getGroupNotice(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0) { finish(errResp(10002, "Missing 'group_id'")); return; }
    const auto proxy = client.session() ? client.session()->httpProxy() : net::HttpProxy{};
    withQunCredentials(client, finish, [groupId, proxy](auto* loop, std::string cookie, std::int32_t bkn, ActionCompletion done) {
        const std::string url =
            "https://web.qun.qq.com/cgi-bin/announce/get_t_list?bkn=" + std::to_string(bkn) +
            "&qid=" + std::to_string(groupId) + "&ft=23&s=-1&n=20";
        net::asyncHttp(
            loop, "GET", url,
            {{"Cookie", std::move(cookie)}, {"Referer", "https://web.qun.qq.com/mannounce/index.html"}},
            {}, kMaxWebBodyBytes,
            [done = std::move(done)](auto response) mutable {
                if (!response.has_value()) { done(errResp(10003, response.error())); return; }
                if (response->status < 200 || response->status >= 300) {
                    done(errResp(10003, "group notice HTTP status " + std::to_string(response->status)));
                    return;
                }
                const auto root = nlohmann::json::parse(response->body, nullptr, false);
                auto notices = parseGroupNoticeJson(root);
                if (!notices.has_value()) { done(errResp(10003, notices.error())); return; }
                done(okResp(std::move(*notices)));
            }, proxy);
    });
}

void sendGroupNotice(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::uint64_t groupId = getJsonU64(params, "group_id");
    const std::string content = getJsonString(params, "content");
    if (groupId == 0 || content.empty()) {
        finish(errResp(10002, "Missing 'group_id' or 'content'"));
        return;
    }
    const int pinned = getJsonI64(params, "pinned", 0) != 0 ? 1 : 0;
    const int type = getJsonI64(params, "type", 1) == 0 ? 1 : static_cast<int>(getJsonI64(params, "type", 1));
    const int confirmRequired = getJsonI64(params, "confirm_required", 1) != 0 ? 1 : 0;
    const int showEditCard = getJsonI64(params, "is_show_edit_card", 1) != 0 ? 1 : 0;
    const int tipWindow = getJsonI64(params, "tip_window_type", 0) != 0 ? 1 : 0;
    const auto proxy = client.session() ? client.session()->httpProxy() : net::HttpProxy{};
    withQunCredentials(client, finish,
        [groupId, content, pinned, type, confirmRequired, showEditCard, tipWindow, proxy](
            auto* loop, std::string cookie, std::int32_t bkn, ActionCompletion done) {
            const nlohmann::json settings = {
                {"is_show_edit_card", showEditCard},
                {"tip_window_type", tipWindow},
                {"confirm_required", confirmRequired},
            };
            const std::string url =
                "https://web.qun.qq.com/cgi-bin/announce/add_qun_notice?bkn=" + std::to_string(bkn);
            const std::string body =
                "qid=" + std::to_string(groupId) +
                "&bkn=" + std::to_string(bkn) +
                "&text=" + urlEncodeForm(content) +
                "&pinned=" + std::to_string(pinned) +
                "&type=" + std::to_string(type) +
                "&settings=" + urlEncodeForm(settings.dump());
            net::asyncHttp(
                loop, "POST", url,
                {{"Cookie", std::move(cookie)},
                 {"Content-Type", "application/x-www-form-urlencoded"},
                 {"Origin", "https://web.qun.qq.com"},
                 {"Referer", "https://web.qun.qq.com/mannounce/edit.html"}},
                body, kMaxWebBodyBytes,
                [done = std::move(done)](auto response) mutable {
                    if (!response.has_value()) { done(errResp(10003, response.error())); return; }
                    if (response->status < 200 || response->status >= 300) {
                        done(errResp(10003, "send group notice HTTP status " + std::to_string(response->status)));
                        return;
                    }
                    const auto root = nlohmann::json::parse(response->body, nullptr, false);
                    if (!root.is_object()) { done(errResp(10003, "Invalid send group notice response")); return; }
                    if (const int ec = root.value("ec", 0); ec != 0) {
                        done(errResp(10003, "send_group_notice rejected (ec=" + std::to_string(ec) + ")"));
                        return;
                    }
                    done(okResp(nullptr));
                }, proxy);
        });
}

void getGroupHonorInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::uint64_t groupId = getJsonU64(params, "group_id");
    std::string type = getJsonString(params, "type", "all");
    if (groupId == 0) { finish(errResp(10002, "Missing 'group_id'")); return; }
    if (type != "all" && !honorTypeCode(type).has_value()) {
        finish(errResp(10002, "Invalid honor type '" + type + "'"));
        return;
    }
    const int queryType = honorTypeCode(type).value_or(1);
    const auto proxy = client.session() ? client.session()->httpProxy() : net::HttpProxy{};
    withQunCredentials(client, finish,
        [groupId, type = std::move(type), queryType, proxy](auto* loop, std::string cookie, std::int32_t, ActionCompletion done) {
            const std::string url =
                "https://qun.qq.com/interactive/honorlist?gc=" + std::to_string(groupId) +
                "&type=" + std::to_string(queryType);
            net::asyncHttp(
                loop, "GET", url,
                {{"Cookie", std::move(cookie)}, {"Referer", "https://qun.qq.com/"}},
                {}, kMaxWebBodyBytes,
                [groupId, type = std::move(type), done = std::move(done)](auto response) mutable {
                    if (!response.has_value()) { done(errResp(10003, response.error())); return; }
                    if (response->status < 200 || response->status >= 300) {
                        done(errResp(10003, "group honor HTTP status " + std::to_string(response->status)));
                        return;
                    }
                    auto parsed = parseGroupHonorHtml(groupId, type, response->body);
                    if (!parsed.has_value()) { done(errResp(10003, parsed.error())); return; }
                    done(okResp(std::move(*parsed)));
                }, proxy);
        });
}

}  // namespace deepsuki::qqnt::onebot11
