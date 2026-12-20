module;
#include <cstdint>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_qzone;
import std;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.qzone;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.util.saturating_u32;

namespace deepsuki::qqnt::onebot11 {

void listQzoneContent(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    if (!client.session() || !client.session()->isOnline()) {
        finish(errResp(10003, "BotSession is not online"));
        return;
    }
    const uint64_t hostUin = getJsonU64(params, "user_id") == 0 ? client.session()->uin() : getJsonU64(params, "user_id");
    if (action == "qzone_list_photos" && getJsonString(params, "album_id").empty()) {
        finish(errResp(10002, "Missing album_id")); return;
    }
    client.fetchCookies({"qzone.qq.com", "user.qzone.qq.com", "h5.qzone.qq.com"},
        [finish = std::move(finish), action, hostUin, params, selfUin = client.session()->uin(), loop = client.session()->eventLoop(), proxy = client.session()->httpProxy()](auto cookies) {
            if (!cookies.has_value()) { finish(errResp(10003, cookies.error())); return; }
            const auto key = cookies->find("qzone.qq.com");
            const std::string pskey = key == cookies->end() ? std::string{} : key->second;
            if (pskey.empty()) { finish(errResp(10003, "qzone p_skey cookie was not returned")); return; }
            const auto gtk = protocol::qzoneGtk(pskey);
            std::string url;
            if (action == "qzone_list_photos") {
                url = protocol::qzonePhotoListUrl(hostUin, selfUin, getJsonString(params, "album_id"), gtk,
                    deepsuki::qqnt::detail::saturatingU32(getJsonU64(params, "page")), 30);
            } else if (action == "qzone_list_group_albums") {
                const auto group = getJsonU64(params, "group_id");
                url = protocol::qunAlbumListUrl(group ? group : hostUin, gtk);
            } else if (action == "qzone_list_feeds") {
                const auto pos = static_cast<uint32_t>(std::min<uint64_t>(getJsonU64(params, "pos"), 500));
                url = protocol::qzoneFeedListUrl(selfUin, gtk, pos);
            } else {
                url = protocol::qzoneAlbumListUrl(hostUin, selfUin, gtk, 0, 30);
            }
            protocol::qzoneHttpGet(loop, url, {{"uin", "o" + std::to_string(selfUin)}, {"p_uin", "o" + std::to_string(selfUin)}, {"p_skey", pskey}}, [finish = std::move(finish)](auto page) {
                if (!page.has_value()) { finish(errResp(10003, page.error())); return; }
                if (page->status < 200 || page->status >= 300) { finish(errResp(10003, "QZone HTTP status " + std::to_string(page->status))); return; }
                nlohmann::json result = nlohmann::json::parse(page->body, nullptr, false);
                if (result.is_discarded()) {
                    const auto start = page->body.find('('), end = page->body.rfind(')');
                    if (start != std::string::npos && end != std::string::npos && end > start)
                        result = nlohmann::json::parse(page->body.substr(start + 1, end - start - 1), nullptr, false);
                }
                if (!result.is_object() || !result.contains("code") || !result["code"].is_number_integer()) {
                    finish(errResp(10003, "Invalid QZone response")); return;
                }
                if (result["code"].get<int>() != 0) {
                    finish(errResp(10003, "QZone rejected the request (code " + std::to_string(result["code"].get<int>()) + ")")); return;
                }
                finish(okResp({{"status", page->status}, {"body", page->body}}));
            }, proxy);
        });
}

void mutateQzoneContent(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    if (!client.session() || !client.session()->isOnline()) {
        finish(errResp(10003, "BotSession is not online")); return;
    }
    const auto self = client.session()->uin();
    const auto target = getJsonU64(params, "user_id") ? getJsonU64(params, "user_id") : self;
    const auto content = getJsonString(params, "content");
    const auto tid = getJsonString(params, "tid");
    const auto album = getJsonString(params, "album_id");
    const auto photo = getJsonString(params, "photo_id");
    const auto name = getJsonString(params, "name");
    if (action == "qzone_publish" && params.contains("visibility") && !params["visibility"].is_string()) {
        finish(errResp(10002, "visibility must be a string")); return;
    }
    const auto visibility = getJsonString(params, "visibility", "public");
    if (action == "qzone_publish" && visibility != "public" &&
        visibility != "friends" && visibility != "private") {
        finish(errResp(10002, "visibility must be public, friends or private")); return;
    }
    std::vector<std::string> zoneImages;
    if (action == "qzone_publish" && params.contains("images")) {
        if (!params["images"].is_array() || params["images"].size() > 9) {
            finish(errResp(10002, "images must be an array of at most 9 base64 images")); return;
        }
        std::size_t totalBytes = 0;
        for (const auto& image : params["images"]) {
            if (!image.is_string()) { finish(errResp(10002, "invalid QZone image")); return; }
            const auto value = image.get<std::string>();
            if (!value.starts_with("base64://") || value.size() <= 9) {
                finish(errResp(10002, "QZone images must use base64://")); return;
            }
            totalBytes += value.size() - 9;
            if (totalBytes > 6U * 1024U * 1024U) {
                finish(errResp(10002, "QZone images exceed size limit")); return;
            }
            zoneImages.push_back(value.substr(9));
        }
    }
    if ((action == "qzone_publish" && content.empty() && zoneImages.empty()) ||
        (action == "qzone_comment" && (content.empty() || tid.empty())) ||
        (action == "qzone_like" && tid.empty()) ||
        (action == "qzone_delete" && tid.empty()) ||
        (action == "qzone_create_album" && name.empty()) ||
        (action == "qzone_delete_album" && album.empty()) ||
        (action == "qzone_delete_photo" && (album.empty() || photo.empty()))) {
        finish(errResp(10002, "Missing required QZone parameter")); return;
    }
    std::map<std::string, std::string> form{{"format", "json"}, {"qzreferrer", "https://user.qzone.qq.com/"}};
    std::string endpoint;
    const auto own = std::to_string(self);
    const auto owner = std::to_string(target);
    if (action == "qzone_publish") {
        endpoint = "taotao.qzone.qq.com/cgi-bin/emotion_cgi_publish_v6";
        form.insert({{"con", content}, {"hostuin", own}, {"syn_tweet_version", "1"}, {"paramstr", "1"}, {"feedversion", "1"}, {"ver", "1"}, {"ugc_right", "1"}, {"to_sign", "0"}, {"code_version", "1"}});
    } else if (action == "qzone_delete") {
        endpoint = "taotao.qzone.qq.com/cgi-bin/emotion_cgi_delete_v6";
        form.insert({{"hostuin", own}, {"tid", tid}, {"code_version", "1"}});
    } else if (action == "qzone_comment") {
        endpoint = "taotao.qzone.qq.com/cgi-bin/emotion_cgi_re_feeds";
        form.insert({{"hostUin", owner}, {"uin", own}, {"topicId", owner + "_" + tid + "__1"}, {"content", content}, {"paramstr", "1"}});
    } else if (action == "qzone_like") {
        const std::string key = "http://user.qzone.qq.com/" + owner + "/mood/" + tid;
        endpoint = "w.qzone.qq.com/cgi-bin/likes/internal_dolike_app";
        form.insert({{"opuin", own}, {"unikey", key}, {"curkey", key}, {"from", "1"}, {"appid", "311"},
                     {"typeid", "0"}, {"abstime", std::to_string(getJsonU64(params, "abstime"))},
                     {"fid", tid}, {"active", "0"}, {"fupdate", "1"}});
    } else {
        endpoint = "photo.qzone.qq.com/cgi-bin/";
        form["hostUin"] = own;
        if (action == "qzone_create_album") {
            endpoint += "cgi_create_album";
            form.insert({{"albumname", name}, {"albumdesc", getJsonString(params, "description")}, {"priv", "1"}});
        } else if (action == "qzone_delete_album") {
            endpoint += "cgi_del_album"; form["topicId"] = album;
        } else {
            endpoint += "cgi_del_photo"; form["topicId"] = album; form["lloc"] = photo;
        }
    }
    client.fetchCookies({"qzone.qq.com"}, [finish = std::move(finish), self, endpoint, action, content, visibility, zoneImages = std::move(zoneImages), form = std::move(form), loop = client.session()->eventLoop(), proxy = client.session()->httpProxy()](auto cookies) mutable {
        if (!cookies) { finish(errResp(10003, cookies.error())); return; }
        const auto it = cookies->find("qzone.qq.com");
        if (it == cookies->end() || it->second.empty()) { finish(errResp(10003, "qzone p_skey cookie was not returned")); return; }
        const auto host = action == "qzone_like" ? "https://h5.qzone.qq.com/proxy/domain/" : "https://user.qzone.qq.com/proxy/domain/";
        const auto url = host + endpoint + "?g_tk=" + std::to_string(protocol::qzoneGtk(it->second));
        auto complete = [finish = std::move(finish), action](auto response) {
            if (!response) { finish(errResp(10003, response.error())); return; }
            if (response->status < 200 || response->status >= 300) { finish(errResp(10003, "QZone HTTP status " + std::to_string(response->status))); return; }
            nlohmann::json body = nlohmann::json::parse(response->body, nullptr, false);
            if (body.is_discarded()) {
                const auto start = response->body.find('('), end = response->body.rfind(')');
                if (start != std::string::npos && end != std::string::npos && end > start)
                    body = nlohmann::json::parse(response->body.substr(start + 1, end - start - 1), nullptr, false);
            }
            if (!body.is_object() || !body.contains("code") || !body["code"].is_number_integer()) {
                finish(errResp(10003, "Invalid QZone response")); return;
            }
            if (body["code"].get<int>() != 0 || (body.contains("subcode") && body["subcode"].is_number_integer() && body["subcode"].get<int>() != 0)) {
                finish(errResp(10003, "QZone rejected the request (code " + std::to_string(body["code"].get<int>()) + ")")); return;
            }
            if (action == "qzone_publish") {
                const bool hasTid = (body.contains("tid") && body["tid"].is_string() && !body["tid"].get<std::string>().empty()) ||
                    (body.contains("t1_tid") && body["t1_tid"].is_string() && !body["t1_tid"].get<std::string>().empty()) ||
                    (body.contains("data") && body["data"].is_object() && body["data"].contains("tid") &&
                     body["data"]["tid"].is_string() && !body["data"]["tid"].get<std::string>().empty());
                if (!hasTid) { finish(errResp(10003, "QZone publish result is uncertain: missing post ID")); return; }
            }
            finish(okResp(body));
        };
        if (action == "qzone_publish") {
            protocol::qzonePublish(loop, self, it->second, content.empty() ? " " : content,
                                   std::move(zoneImages), visibility, std::move(complete), {}, proxy);
        } else {
            protocol::qzoneHttpPost(loop, url, self, it->second, std::move(form), std::move(complete), proxy);
        }
    });
}

} // namespace deepsuki::qqnt::onebot11
