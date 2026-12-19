#include <nlohmann/json.hpp>

import std;
import deepsuki.qqnt.milky.server;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.session.bot_session_types;

import deepsuki.qqnt.net.http;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.session.qr_login_state;

#include "qqnt_api_internal.hpp"

namespace deepsuki::qqnt::native_detail {
namespace {

void emitEvent(ds_qqnt_event_cb event_cb, void* user_data, const char* type, const nlohmann::json& json) {
    if (!event_cb) {
        return;
    }
    const std::string dumped = json.dump();
    event_cb(type, dumped.c_str(), user_data);
}

}  // namespace

runtime::BotClientCallbacks makeBotClientCallbacks(
    ds_qqnt_event_cb event_cb,
    void* user_data,
    bool report_self_message,
    std::function<uint64_t()> get_uin) {
    runtime::BotClientCallbacks callbacks;
    callbacks.onQrCode = [event_cb, user_data](std::vector<uint8_t> png, std::string url) {
        emitEvent(
            event_cb,
            user_data,
            "qr_code",
            {{"png_base64", net::base64Encode(png)}, {"has_url", !url.empty()}});
    };
    callbacks.onStateChanged = [event_cb, user_data](session::QrLoginState state) {
        emitEvent(event_cb, user_data, "state_changed", {{"state", static_cast<int>(state)}});
    };
    callbacks.onLoginResult = [event_cb, user_data](bool ok, int rc, std::string msg) {
        emitEvent(event_cb, user_data, "login_result", {{"success", ok}, {"retcode", rc}, {"message", msg}});
    };
    callbacks.onOnline = [event_cb, user_data, get_uin = std::move(get_uin)]() {
        emitEvent(event_cb, user_data, "online", {{"uin", get_uin()}});
    };
    callbacks.onOffline = [event_cb, user_data](std::string reason, std::string title, std::string msg) {
        emitEvent(event_cb, user_data, "offline", {{"reason", reason}, {"title", title}, {"message", msg}});
    };
    callbacks.onMessage = [event_cb, user_data, report_self_message](const protocol::BotMessage& msg, int64_t id) {
        if (msg.isOutgoing && !report_self_message) {
            return;
        }
        emitEvent(event_cb, user_data, "message", {
            {"message_id", id},
            {"chat_type", static_cast<int>(msg.chatType)},
            {"peer_uin", msg.peerUin},
            {"sender_uin", msg.senderUin},
            {"sequence", msg.sequence},
        });
    };
    return callbacks;
}

}  // namespace deepsuki::qqnt::native_detail
