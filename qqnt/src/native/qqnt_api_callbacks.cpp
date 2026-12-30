
import std;
import deepsuki.qqnt.milky.server;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.session.bot_session_types;

import deepsuki.qqnt.net.http;
import deepsuki.qqnt.onebot11.message_payload;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.session.qr_login_state;

#include "qqnt_api_internal.hpp"

import nlohmann.json;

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
            {"segments", onebot11::buildMessagePayloadJson(msg.segments, "array")},
        });
    };
    callbacks.onNotice = [event_cb, user_data](const protocol::PushEvent& notice) {
        nlohmann::json payload;
        if (const auto* fr = std::get_if<protocol::FriendRecallNotice>(&notice)) {
            payload = {
                {"notice_type", "friend_recall"},
                {"from_uin", fr->fromUin},
                {"to_uin", fr->toUin},
                {"sequence", fr->sequence},
                {"tip", fr->tip},
            };
        } else if (const auto* gr = std::get_if<protocol::GroupRecallNotice>(&notice)) {
            payload = {
                {"notice_type", "group_recall"},
                {"group_id", gr->groupUin},
                {"operator_id", gr->operatorUin},
                {"user_id", gr->authorUin},
                {"sequence", gr->sequence},
                {"tip", gr->tip},
            };
        } else if (const auto* gn = std::get_if<protocol::GroupNudgeNotice>(&notice)) {
            payload = {
                {"notice_type", "notify"},
                {"sub_type", "poke"},
                {"group_id", gn->groupUin},
                {"user_id", gn->operatorUin},
                {"target_id", gn->targetUin},
                {"action", gn->action},
                {"suffix", gn->suffix},
            };
        } else if (const auto* fn = std::get_if<protocol::FriendNudgeNotice>(&notice)) {
            payload = {
                {"notice_type", "notify"},
                {"sub_type", "poke"},
                {"user_id", fn->operatorUin},
                {"target_id", fn->targetUin},
                {"action", fn->action},
                {"suffix", fn->suffix},
            };
        } else if (const auto* mute = std::get_if<protocol::GroupMuteNotice>(&notice)) {
            payload = {
                {"notice_type", "group_ban"},
                {"sub_type", mute->duration == 0 ? "lift_ban" : "ban"},
                {"group_id", mute->groupUin},
                {"operator_id", mute->operatorUin},
                {"operator_uid", mute->operatorUid},
                {"user_id", mute->targetUin},
                {"user_uid", mute->targetUid},
                {"duration", mute->duration},
            };
        } else if (const auto* admin = std::get_if<protocol::GroupAdminNotice>(&notice)) {
            payload = {
                {"notice_type", "group_admin"},
                {"sub_type", admin->isSet ? "set" : "unset"},
                {"group_id", admin->groupUin},
                {"user_id", admin->targetUin},
                {"user_uid", admin->targetUid},
            };
        } else if (const auto* react = std::get_if<protocol::GroupReactionNotice>(&notice)) {
            payload = {
                {"notice_type", "group_msg_emoji_like"},
                {"group_id", react->groupUin},
                {"sequence", react->sequence},
                {"user_id", react->operatorUin},
                {"code", react->code},
                {"count", react->count},
                {"is_add", react->isAdd},
            };
        } else if (const auto* mc = std::get_if<protocol::GroupMemberChangeNotice>(&notice)) {
            payload = {
                {"notice_type", mc->isIncrease ? "group_increase" : "group_decrease"},
                {"sub_type", mc->subType},
                {"group_id", mc->groupUin},
                {"user_id", mc->memberUin},
                {"operator_id", mc->operatorUin},
            };
        } else {
            return;
        }
        emitEvent(event_cb, user_data, "notice", payload);
    };
    callbacks.onRequest = [event_cb, user_data](const protocol::PushEvent& req) {
        nlohmann::json payload;
        if (const auto* fr = std::get_if<protocol::FriendRequestNotice>(&req)) {
            payload = {
                {"request_type", "friend"},
                {"user_id", fr->sourceUin},
                {"user_uid", fr->sourceUid},
                {"comment", fr->message},
                {"source", fr->source},
            };
        } else if (const auto* jr = std::get_if<protocol::GroupJoinRequestNotice>(&req)) {
            payload = {
                {"request_type", "group"},
                {"sub_type", "add"},
                {"group_id", jr->groupUin},
                {"user_id", jr->targetUin},
                {"user_uid", jr->targetUid},
                {"comment", jr->comment},
            };
        } else if (const auto* inv = std::get_if<protocol::GroupInviteNotice>(&req)) {
            payload = {
                {"request_type", "group"},
                {"sub_type", "invite"},
                {"group_id", inv->groupUin},
                {"invitor_id", inv->invitorUin},
                {"invitor_uid", inv->invitorUid},
                {"user_id", inv->targetUin},
                {"user_uid", inv->targetUid},
            };
        } else {
            return;
        }
        emitEvent(event_cb, user_data, "request", payload);
    };
    return callbacks;
}

}  // namespace deepsuki::qqnt::native_detail
