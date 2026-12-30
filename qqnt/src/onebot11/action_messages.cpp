module;
#include <cstdint>

module deepsuki.qqnt.onebot11.action_messages;
import std;
import nlohmann.json;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.onebot11.forward_nodes;
import deepsuki.qqnt.onebot11.message_payload;
import deepsuki.qqnt.protocol.long_msg;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {

namespace {

void resolveReplySegments(
    const runtime::MessageIdStore& messages,
    std::vector<protocol::MessageSegment>& segs) {
    for (auto& seg : segs) {
        if (seg.kind == protocol::SegmentKind::Reply && seg.replySeq != 0) {
            if (auto rec = messages.findById(static_cast<int64_t>(seg.replySeq));
                rec.has_value()) {
                seg.replySeq = rec->sequence;
                if (seg.replySenderUin == 0) {
                    seg.replySenderUin = rec->senderUin;
                }
                if (seg.replySenderUid.empty()) {
                    seg.replySenderUid = rec->senderUid;
                }
                if (seg.replyTime == 0) {
                    seg.replyTime = rec->timestamp;
                }
                if (seg.replyMsgUid == 0) {
                    seg.replyMsgUid = rec->qqMsgUid;
                }
            }
        }
    }
}

} // namespace

void getMessage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    const std::string& postFormat,
    ActionCompletion finish) {
    const int64_t msgId = getJsonI64(params, "message_id");
    auto rec = client.messageStore().findById(msgId);
    if (!rec.has_value()) {
        finish(errResp(10004, "Message not found"));
        return;
    }
    const bool isGroup = (rec->chatType == protocol::ChatType::Group);
    nlohmann::json data = {
        {"time", static_cast<int64_t>(rec->timestamp)},
        {"message_type", isGroup ? "group" : "private"},
        {"message_id", rec->messageId},
        {"real_id", rec->sequence},
        {"sender", {{"user_id", rec->senderUin}, {"nickname", rec->senderName}}},
        {"message", buildMessagePayloadJson(rec->segments, postFormat)},
        {"raw_message", segmentsToCqString(rec->segments)},
    };
    if (isGroup) {
        data["group_id"] = rec->peerUin;
    } else {
        data["user_id"] = rec->peerUin;
    }
    finish(okResp(std::move(data)));
}

void sendMessage(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    if (!client.session() || !client.session()->isOnline()) {
        finish(errResp(10003, "BotSession is not online"));
        return;
    }
    if (!params.is_object() || !params.contains("message")) {
        finish(errResp(10002, "Missing required parameter 'message'"));
        return;
    }
    const bool autoEscape = getJsonBool(params, "auto_escape", false);
    auto parsedSegs = parseMessageJson(params.at("message"), autoEscape);
    if (!parsedSegs.has_value()) {
        finish(errResp(10002, parsedSegs.error()));
        return;
    }
    if (auto decoded = decodeForwardNodes(*parsedSegs); !decoded) {
        finish(errResp(10003, decoded.error()));
        return;
    }
    resolveReplySegments(client.messageStore(), *parsedSegs);

    uint64_t groupId = getJsonU64(params, "group_id");
    uint64_t userId = getJsonU64(params, "user_id");
    const std::string msgType = getJsonString(params, "message_type");

    bool isGroup = false;
    if (action == "send_group_msg" || msgType == "group" || (action == "send_msg" && msgType.empty() && groupId != 0)) {
        isGroup = true;
    }

    if (isGroup) {
        if (groupId == 0) {
            finish(errResp(10002, "Missing or invalid 'group_id'"));
            return;
        }
        client.sendGroupMessage(
            groupId,
            std::move(*parsedSegs),
            [finish = std::move(finish)](
                std::expected<runtime::SentMessageInfo, std::string> res) {
                if (!res.has_value()) {
                    finish(errResp(10003, res.error()));
                    return;
                }
                finish(okResp({{"message_id", res->messageId}}));
            });
    } else {
        if (userId == 0) {
            finish(errResp(10002, "Missing or invalid 'user_id'"));
            return;
        }
        client.sendPrivateMessage(
            userId,
            std::move(*parsedSegs),
            [finish = std::move(finish)](
                std::expected<runtime::SentMessageInfo, std::string> res) {
                if (!res.has_value()) {
                    finish(errResp(10003, res.error()));
                    return;
                }
                finish(okResp({{"message_id", res->messageId}}));
            });
    }
}

void deleteMessage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const int64_t msgId = getJsonI64(params, "message_id");
    if (msgId <= 0) {
        finish(errResp(10002, "Missing or invalid 'message_id'"));
        return;
    }
    client.recallMessageById(
        msgId,
        [finish = std::move(finish)](std::expected<void, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            finish(okResp(nullptr));
        });
}

void setEssenceMessage(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const int64_t msgId = getJsonI64(params, "message_id");
    auto rec = client.messageStore().findById(msgId);
    if (!rec.has_value() || rec->chatType != protocol::ChatType::Group) {
        finish(errResp(10004, "Group message not found for essence operation"));
        return;
    }
    client.setEssenceMessage(
        rec->peerUin,
        rec->sequence,
        rec->random,
        action == "set_essence_msg",
        [finish = std::move(finish)](std::expected<void, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            finish(okResp(nullptr));
        });
}

void sendForwardMessage(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    if (!params.contains("messages") || !params.at("messages").is_array()) {
        finish(errResp(10002, "Missing messages array"));
        return;
    }
    const bool isGroup = action == "send_group_forward_msg" || getJsonU64(params, "group_id") != 0;
    const auto peer = getJsonU64(params, isGroup ? "group_id" : "user_id");
    if (peer == 0) {
        finish(errResp(10002, isGroup ? "Missing 'group_id'" : "Missing 'user_id'"));
        return;
    }
    auto seg = parseForwardMessage(params.at("messages"));
    if (!seg) {
        finish(errResp(10003, seg.error()));
        return;
    }
    auto done = [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp({{"message_id", res->messageId}}));
    };
    if (isGroup) {
        client.sendGroupMessage(peer, {std::move(*seg)}, std::move(done));
    } else {
        client.sendPrivateMessage(peer, {std::move(*seg)}, std::move(done));
    }
}

void getForwardMessage(
    runtime::BotClient& client,
    const nlohmann::json& params,
    const std::string& postFormat,
    ActionCompletion finish) {
    const std::string resId = params.contains("id") ? getJsonString(params, "id") : getJsonString(params, "message_id");
    if (resId.empty() || !client.session()) { finish(errResp(10002, "Missing forward id")); return; }
    const uint64_t groupId = getJsonU64(params, "group_id");
    const bool isGroup = groupId != 0;
    const std::string selfUid = client.session()->uid();
    msf::SsoRequestOptions opts;
    opts.command = "trpc.group.long_msg_interface.MsgService.SsoRecvLongMsg";
    opts.payload = protocol::buildLongMsgRecvRequest(isGroup, selfUid, resId);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    client.session()->sendSsoRequest(
        std::move(opts),
        [finish = std::move(finish), selfUin = client.session()->uin(), format = postFormat](auto resp) {
            if (!resp.has_value() || resp->retcode != 0) {
                finish(errResp(10003, resp.has_value() ? "forward fetch failed" : resp.error().message));
                return;
            }
            auto parsed = protocol::parseLongMsgRecvResponse(resp->payload, selfUin);
            if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
            nlohmann::json messages = nlohmann::json::array();
            for (const auto& msg : *parsed) {
                messages.push_back({
                    {"user_id", msg.senderUin},
                    {"nickname", msg.senderName},
                    {"time", msg.timestamp},
                    {"content", buildMessagePayloadJson(msg.segments, format)},
                });
            }
            finish(okResp({{"messages", std::move(messages)}}));
        });
}

void markMessageAsRead(
    runtime::BotClient& client,
    const std::string& action,
    const nlohmann::json& params,
    ActionCompletion finish) {
    auto done = [finish = std::move(finish)](std::expected<void, std::string> res) mutable {
        if (!res.has_value()) {
            finish(errResp(10003, res.error()));
            return;
        }
        finish(okResp(nullptr));
    };

    if (action == "_mark_all_as_read") {
        auto peers = std::make_shared<std::vector<runtime::MessageRecord>>(
            client.messageStore().latestPerPeer());
        if (peers->empty()) {
            done({});
            return;
        }
        auto idx = std::make_shared<std::size_t>(0);
        auto step = std::make_shared<std::function<void()>>();
        std::weak_ptr<std::function<void()>> weakStep = step;
        *step = [&client, peers, idx, weakStep, done = std::move(done)]() mutable {
            if (*idx >= peers->size()) {
                done({});
                return;
            }
            const auto& rec = (*peers)[(*idx)++];
            auto next = [s = weakStep.lock()](std::expected<void, std::string>) {
                if (s) (*s)();
            };
            if (rec.chatType == protocol::ChatType::Group) {
                client.markGroupMessagesRead(rec.peerUin, rec.sequence, std::move(next));
            } else {
                client.markPrivateMessagesRead(rec.peerUin, rec.sequence, rec.timestamp, std::move(next));
            }
        };
        (*step)();
        return;
    }

    const int64_t messageId = getJsonI64(params, "message_id");
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    const uint64_t seq = getJsonU64(params, "message_seq");

    if (messageId != 0 && action != "mark_group_msg_as_read" && groupId == 0 && userId == 0) {
        client.markMessageReadById(messageId, std::move(done));
        return;
    }
    if (action == "mark_group_msg_as_read" || (action == "mark_msg_as_read" && groupId != 0)) {
        if (groupId == 0) {
            done(std::unexpected(std::string("Missing 'group_id'")));
            return;
        }
        if (seq != 0) {
            client.markGroupMessagesRead(groupId, seq, std::move(done));
            return;
        }
        if (messageId != 0) {
            if (auto rec = client.messageStore().findById(messageId); rec.has_value() && rec->sequence != 0) {
                client.markGroupMessagesRead(groupId, rec->sequence, std::move(done));
                return;
            }
        }
        client.fetchGroupExtra(groupId, [&client, groupId, done = std::move(done)](auto extra) mutable {
            if (!extra.has_value()) {
                done(std::unexpected(extra.error()));
                return;
            }
            client.markGroupMessagesRead(groupId, extra->latestMessageSeq, std::move(done));
        });
        return;
    }
    if (action == "mark_private_msg_as_read" || (action == "mark_msg_as_read" && userId != 0)) {
        if (userId == 0) {
            done(std::unexpected(std::string("Missing 'user_id'")));
            return;
        }
        if (messageId != 0 && seq == 0) {
            if (auto rec = client.messageStore().findById(messageId); rec.has_value()) {
                client.markPrivateMessagesRead(
                    userId,
                    rec->sequence != 0 ? rec->sequence : rec->clientSequence,
                    rec->timestamp,
                    std::move(done));
                return;
            }
        }
        client.markPrivateMessagesRead(userId, seq, getJsonU64(params, "time"), std::move(done));
        return;
    }
    if (messageId != 0) {
        client.markMessageReadById(messageId, std::move(done));
        return;
    }
    finish(errResp(10002, "Missing 'message_id', 'group_id', or 'user_id'"));
}

} // namespace deepsuki::qqnt::onebot11
