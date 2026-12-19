module;
#include <cstdint>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_interactions;
import std;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {

void sendPoke(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    if (userId == 0) { finish(errResp(10002, "Missing 'user_id'")); return; }
    const bool isGroup = (groupId != 0 && action != "friend_poke");
    client.sendNudge(isGroup ? groupId : userId, userId, isGroup, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupReaction(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const int64_t msgId = getJsonI64(params, "message_id");
    uint64_t groupId = getJsonU64(params, "group_id");
    uint64_t seq = getJsonU64(params, "message_seq");
    if (msgId > 0) {
        if (auto rec = client.messageStore().findById(msgId); rec.has_value() && rec->chatType == protocol::ChatType::Group) {
            groupId = rec->peerUin;
            seq = rec->sequence;
        }
    }
    const std::string code = params.contains("emoji_id")
                                 ? getJsonString(params, "emoji_id")
                                 : getJsonString(params, "code");
    const bool isAdd = params.contains("set")
                           ? getJsonBool(params, "set", true)
                           : getJsonBool(params, "is_add", true);
    if (groupId == 0 || seq == 0 || code.empty()) {
        finish(errResp(10002, "Missing message target or emoji code"));
        return;
    }
    client.setGroupReaction(groupId, seq, code, isAdd, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void sendLike(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t userId = getJsonU64(params, "user_id");
    const uint32_t times = static_cast<uint32_t>(getJsonU64(params, "times") == 0 ? 1 : getJsonU64(params, "times"));
    if (userId == 0) { finish(errResp(10002, "Missing 'user_id'")); return; }
    client.sendFriendLike(userId, times, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void recallPoke(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    protocol::RecallNudgeRequest req;
    const int64_t messageId = getJsonI64(params, "message_id");
    req.tipsSeqId = getJsonU64(params, "tips_seq_id");
    if (messageId > 0) {
        if (auto rec = client.messageStore().findById(messageId); rec.has_value()) {
            req.group = rec->chatType == protocol::ChatType::Group;
            req.peerUin = rec->peerUin;
            req.sequence = rec->sequence;
            req.time = rec->timestamp;
            req.messageUid = rec->qqMsgUid;
        }
    }
    if (getJsonU64(params, "group_id") != 0) {
        req.group = true;
        req.peerUin = getJsonU64(params, "group_id");
    } else if (getJsonU64(params, "user_id") != 0 && req.peerUin == 0) {
        req.peerUin = getJsonU64(params, "user_id");
    }
    if (getJsonU64(params, "message_seq") != 0) req.sequence = getJsonU64(params, "message_seq");
    if (getJsonU64(params, "time") != 0) req.time = getJsonU64(params, "time");
    if (getJsonU64(params, "message_uid") != 0) req.messageUid = getJsonU64(params, "message_uid");
    client.recallNudge(req, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setInputStatus(
    const std::shared_ptr<runtime::BotClient>& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const auto userId = getJsonU64(params, "user_id");
    const auto eventType = getJsonI64(params, "event_type", -1);
    if (userId == 0 || eventType < 0 || eventType > 4) {
        finish(errResp(10002, "Invalid user_id or event_type"));
        return;
    }
    auto session = client->session();
    if (!session || !session->isOnline()) {
        finish(errResp(10003, "Session is not online"));
        return;
    }
    auto send = [client, session, userId, eventType, finish]() {
        const auto uid = userId == session->uin() ? session->uid() : client->contacts().resolveUid(userId);
        if (uid.empty()) {
            finish(errResp(10004, "Could not resolve user identity"));
            return;
        }
        msf::SsoRequestOptions opts;
        opts.command = "OidbSvcTrpcTcp.0xcd4_1";
        opts.payload = protocol::buildInputStatusOidb(uid, static_cast<std::uint32_t>(eventType));
        opts.protocol = codec::ServiceProtocol::Protocol12;
        opts.encrypt = codec::EncryptType::D2Key;
        opts.signIfWhitelisted = true;
        session->sendSsoRequest(std::move(opts), [finish](auto response) {
            if (!response || response->retcode != 0) {
                finish(errResp(10003, response ? "Input status request failed" : response.error().message));
                return;
            }
            auto oidb = protocol::decodeOidb(response->payload);
            if (!oidb || oidb->result != 0 || oidb->command != 0xcd4 || oidb->service != 1) {
                finish(errResp(10003, "Input status request rejected"));
                return;
            }
            finish(okResp(nlohmann::json::object()));
        });
    };
    if (userId == session->uin() || !client->contacts().resolveUid(userId).empty()) send();
    else client->fetchFriends(false, [client, userId, send, finish](auto result) {
        if (result && !client->contacts().resolveUid(userId).empty()) { send(); return; }
        client->fetchStranger(userId, [send, finish](auto stranger) {
            if (!stranger) { finish(errResp(10003, stranger.error())); return; }
            send();
        });
    });
}

} // namespace deepsuki::qqnt::onebot11
