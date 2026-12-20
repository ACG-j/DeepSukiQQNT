module;
#include <cstdint>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_account;
import std;
import deepsuki.qqnt;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.qzone;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {

namespace {

int32_t computeGtk(std::string_view skey) noexcept {
    int32_t hash = 5381;
    for (unsigned char c : skey) {
        hash += (hash << 5) + static_cast<int32_t>(c);
    }
    return hash & 0x7FFFFFFF;
}

} // namespace

void getStatus(
    runtime::BotClient& client,
    ActionCompletion finish) {
    const bool online = client.session() && client.session()->isOnline();
    finish(okResp({{"online", online}, {"good", online}}));
}

void getVersionInfo(
    ActionCompletion finish) {
    finish(okResp(
        {{"app_name", "DeepSuki-QQNT"},
         {"app_version", std::string(kFrameworkVersion)},
         {"protocol_version", "v11"}}));
}

void getLoginInfo(
    runtime::BotClient& client,
    ActionCompletion finish) {
    if (!client.session() || client.session()->uin() == 0) {
        finish(errResp(10003, "BotSession is not authenticated"));
        return;
    }
    const auto uin = client.session()->uin();
    client.loadSelfProfile([finish = std::move(finish), uin](std::string nick) {
        finish(okResp({{"user_id", uin}, {"nickname", std::move(nick)}}));
    });
}

void getAccountCredentials(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::string domain = protocol::qzoneCookieDomain(getJsonString(params, "domain", "qun.qq.com"));
    client.fetchCookies(
        {domain},
        [action, domain, selfUin = client.session() ? client.session()->uin() : 0, finish = std::move(finish)](
            std::expected<std::map<std::string, std::string>, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            std::string cookieStr = selfUin ? "uin=o" + std::to_string(selfUin) + "; p_uin=o" + std::to_string(selfUin) : "";
            int32_t token = 0;
            const auto found = res->find(domain);
            if (found == res->end() || found->second.empty()) {
                finish(errResp(10003, "Requested domain p_skey was not returned"));
                return;
            }
            if (!cookieStr.empty()) cookieStr += "; ";
            cookieStr += "p_skey=" + found->second;
            token = computeGtk(found->second);
            if (action == "get_csrf_token") {
                finish(okResp({{"token", token}}));
            } else if (action == "get_cookies") {
                finish(okResp({{"cookies", cookieStr}}));
            } else {
                finish(okResp({{"cookies", cookieStr}, {"csrf_token", token}}));
            }
        });
}

void setOnlineStatus(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    protocol::SetStatusRequest req;
    req.status = static_cast<int32_t>(getJsonI64(params, "status") == 0 ? 10 : getJsonI64(params, "status"));
    client.setOnlineStatus(req, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        if (res->errCode != 0) { finish(errResp(10003, res->errMsg)); return; }
        finish(okResp(nullptr));
    });
}

void setSelfLongNick(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const nlohmann::json* field = nullptr;
    if (params.is_object()) {
        if (params.contains("longNick")) field = &params.at("longNick");
        else if (params.contains("long_nick")) field = &params.at("long_nick");
    }
    if (!field || !field->is_string()) {
        finish(errResp(10002, "Missing string parameter 'longNick'"));
        return;
    }
    client.setSelfLongNick(field->get<std::string>(), [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void getOnlineClients(
    ActionCompletion finish) {
    // NTQQ exposes no single-packet SSO query for other logged-in devices.
    finish(okResp({{"clients", nlohmann::json::array()}}));
}

} // namespace deepsuki::qqnt::onebot11
