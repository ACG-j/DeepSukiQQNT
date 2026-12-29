module;
#include <atomic>
#include <cstdint>

module deepsuki.qqnt.onebot11.event_subscription;
import std;
import mcpplibs.mwrap.trantor;
import nlohmann.json;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.cq_codec;
import deepsuki.qqnt.onebot11.message_payload;
import deepsuki.qqnt.onebot11.meta_events;
import deepsuki.qqnt.onebot11.server_lifetime;
import deepsuki.qqnt.onebot11.webhook_sender;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {

EventSubscription::EventSubscription(
    std::shared_ptr<const ServerLifetime> state, std::shared_ptr<runtime::BotClient> bot,
    std::shared_ptr<const OneBot11Config> cfg, std::function<void(std::string_view)> eventPublisher)
    : lifetime(std::move(state)), client(std::move(bot)), config(std::move(cfg)),
      publish(std::move(eventPublisher)), meta(client) {}

void EventSubscription::startHeartbeat() {
    if (config->enableHeartbeats && config->heartbeatIntervalMs > 0) {
        const double seconds = static_cast<double>(config->heartbeatIntervalMs) / 1000.0;
        heartbeatTimer = lifetime->loop->runEvery(seconds, [weak = weak_from_this()] {
            if (auto self = weak.lock(); self && self->lifetime->running.load()) {
                self->broadcastEvent(self->meta.heartbeat(self->config->heartbeatIntervalMs));
            }
        });
    }
}

void EventSubscription::stop() {
    if (listenerId != 0) {
        client->removeListener(listenerId);
        listenerId = 0;
    }
    if (heartbeatTimer != 0) {
        lifetime->loop->invalidateTimer(heartbeatTimer);
        heartbeatTimer = 0;
    }
}

void EventSubscription::broadcastEvent(const nlohmann::json& event) {
    const auto text = event.dump();
    if (publish) {
        publish(text);
    }
    if (lifetime->running.load() && !config->httpPostUrls.empty()) {
        webhooks.post(lifetime->loop, *config, meta.selfId(), text);
    }
}

void EventSubscription::subscribe() {
    if (!client) return;
    auto weak = weak_from_this();
    runtime::BotClientCallbacks cbs;
    cbs.onOnline = [weak] {
        if (auto self = weak.lock()) self->broadcastEvent(self->meta.lifecycle("enable"));
    };
    cbs.onOffline = [weak](std::string, std::string, std::string) {
        if (auto self = weak.lock()) self->broadcastEvent(self->meta.lifecycle("disable"));
    };
    cbs.onMessage = [weak](const protocol::BotMessage& msg, int64_t messageId) {
        if (auto self = weak.lock(); self && self->lifetime->running.load()) self->onMessage(msg, messageId);
    };
    cbs.onNotice = [weak](const protocol::PushEvent& notice) {
        if (auto self = weak.lock(); self && self->lifetime->running.load()) self->onNotice(notice);
    };
    cbs.onRequest = [weak](const protocol::PushEvent& request) {
        if (auto self = weak.lock(); self && self->lifetime->running.load()) self->onRequest(request);
    };
    listenerId = client->addListener(std::move(cbs));
}

void EventSubscription::onMessage(const protocol::BotMessage& msg, int64_t messageId) {
    if (msg.isOutgoing && !config->reportSelfMessage) {
        return;
    }
    std::vector<protocol::MessageSegment> resolvedSegs = msg.segments;
    for (auto& seg : resolvedSegs) {
        if (seg.kind == protocol::SegmentKind::Reply && seg.replySeq != 0) {
            if (auto found = client->messageStore().findIdBySeq(
                    msg.chatType, msg.peerUin, seg.replySeq);
                found.has_value()) {
                seg.replySeq = static_cast<uint64_t>(*found);
            }
        }
    }
    const bool isGroup = msg.chatType == protocol::ChatType::Group;
    auto publish = [weakThis = weak_from_this(), msg, messageId](std::vector<protocol::MessageSegment> segs) {
        auto current = weakThis.lock();
        if (!current || !current->lifetime->running.load()) {
            return;
        }
        const std::string raw = segmentsToCqString(segs);
        nlohmann::json ev = {
            {"time", static_cast<int64_t>(msg.timestamp ? msg.timestamp : std::time(nullptr))},
            {"self_id", current->meta.selfId()},
            {"post_type", "message"},
            {"message_type", msg.chatType == protocol::ChatType::Group ? "group" : "private"},
            {"sub_type",
             msg.chatType == protocol::ChatType::Group
                 ? "normal"
                 : (msg.chatType == protocol::ChatType::Temp ? "group" : "friend")},
            {"message_id", messageId},
            {"real_id", msg.sequence},
            {"user_id", msg.senderUin},
            {"message", buildMessagePayloadJson(segs, current->config->postFormat)},
            {"raw_message", raw},
            {"font", 0},
        };
        if (msg.chatType == protocol::ChatType::Group) {
            const char* role = "member";
            if (auto member = current->client->contacts().findGroupMember(msg.peerUin, msg.senderUin);
                member.has_value()) {
                if (member->permission == protocol::GroupMemberPermission::Owner) {
                    role = "owner";
                } else if (member->permission == protocol::GroupMemberPermission::Admin) {
                    role = "admin";
                }
            }
            ev["group_id"] = msg.peerUin;
            ev["sender"] = {
                {"user_id", msg.senderUin},
                {"nickname", msg.senderName.empty() ? msg.senderCard : msg.senderName},
                {"card", msg.senderCard},
                {"role", role},
            };
        } else {
            ev["sender"] = {
                {"user_id", msg.senderUin},
                {"nickname", msg.senderName},
            };
        }
        current->broadcastEvent(ev);
    };
    std::vector<std::size_t> mediaIndexes;
    for (std::size_t i = 0; i < resolvedSegs.size(); ++i) {
        const auto& seg = resolvedSegs[i];
        const bool signedUrl = seg.url.find("&rkey=") != std::string::npos;
        const bool isDownloadable =
            seg.kind == protocol::SegmentKind::Image || seg.kind == protocol::SegmentKind::Record;
        if (isDownloadable && !seg.ntv2IndexNode.empty() && !signedUrl) {
            mediaIndexes.push_back(i);
        }
    }
    if (mediaIndexes.empty()) {
        publish(std::move(resolvedSegs));
    } else {
        struct MediaResolve {
            int pending{0};
            bool launching{true};
            bool published{false};
        };
        auto state = std::make_shared<MediaResolve>();
        state->pending = static_cast<int>(mediaIndexes.size());
        auto segments = std::make_shared<std::vector<protocol::MessageSegment>>(std::move(resolvedSegs));
        auto finishOne = [state, segments, publish]() {
            if (--state->pending != 0 || state->launching || state->published) {
                return;
            }
            state->published = true;
            publish(std::move(*segments));
        };
        for (const std::size_t index : mediaIndexes) {
            auto done = [segments, index, finishOne](std::string url) {
                if (!url.empty()) {
                    (*segments)[index].url = std::move(url);
                }
                finishOne();
            };
            if ((*segments)[index].kind == protocol::SegmentKind::Record) {
                client->resolveRecordDownloadUrl(isGroup, msg.peerUin, (*segments)[index], std::move(done));
            } else {
                client->resolveImageDownloadUrl(isGroup, msg.peerUin, (*segments)[index], std::move(done));
            }
        }
        state->launching = false;
        if (state->pending == 0 && !state->published) {
            state->published = true;
            publish(std::move(*segments));
        }
    }
    for (const auto& seg : msg.segments) {
        if (seg.kind != protocol::SegmentKind::File) {
            continue;
        }
        if (msg.chatType == protocol::ChatType::Group) {
            broadcastEvent({
                {"time", static_cast<int64_t>(msg.timestamp ? msg.timestamp : std::time(nullptr))},
                {"self_id", meta.selfId()},
                {"post_type", "notice"},
                {"notice_type", "group_upload"},
                {"group_id", msg.peerUin},
                {"user_id", msg.senderUin},
                {"file", {{"id", seg.fileId}, {"name", seg.fileName}, {"size", seg.fileSize}, {"busid", seg.busiType}}},
            });
        } else {
            const int64_t eventTime = static_cast<int64_t>(msg.timestamp ? msg.timestamp : std::time(nullptr));
            const uint64_t selfId = meta.selfId();
            const uint64_t senderUin = msg.senderUin;
            auto publishOfflineFile = [this, eventTime, selfId, senderUin,
                                       fileId = seg.fileId, fileName = seg.fileName,
                                       fileSize = seg.fileSize, fileHash = seg.fileHash](std::string url) {
                nlohmann::json fileObj = {
                    {"id", fileId},
                    {"name", fileName},
                    {"size", fileSize},
                    {"url", std::move(url)},
                };
                if (!fileHash.empty()) {
                    fileObj["file_hash"] = fileHash;
                }
                broadcastEvent({
                    {"time", eventTime},
                    {"self_id", selfId},
                    {"post_type", "notice"},
                    {"notice_type", "offline_file"},
                    {"user_id", senderUin},
                    {"file", std::move(fileObj)},
                });
            };
            if (seg.url.empty() && !seg.fileId.empty()) {
                client->resolveFileDownloadUrl(
                    seg.fileId, seg.fileHash, seg.fileName, std::move(publishOfflineFile));
            } else {
                publishOfflineFile(seg.url);
            }
        }
    }
}

void EventSubscription::onNotice(const protocol::PushEvent& notice) {
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    if (const auto* fr = std::get_if<protocol::FriendRecallNotice>(&notice)) {
        const uint64_t peer = fr->fromUin != 0 ? fr->fromUin : fr->toUin;
        const auto msgId = client->messageStore().findIdBySeq(
            protocol::ChatType::Private, peer, fr->sequence);
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "notice"},
            {"notice_type", "friend_recall"},
            {"user_id", fr->fromUin},
            {"message_id", msgId.value_or(static_cast<int64_t>(fr->sequence))},
        });
    } else if (const auto* gr = std::get_if<protocol::GroupRecallNotice>(&notice)) {
        const auto msgId = client->messageStore().findIdBySeq(
            protocol::ChatType::Group, gr->groupUin, gr->sequence);
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "notice"},
            {"notice_type", "group_recall"},
            {"group_id", gr->groupUin},
            {"user_id", gr->authorUin},
            {"operator_id", gr->operatorUin},
            {"message_id", msgId.value_or(static_cast<int64_t>(gr->sequence))},
        });
    } else if (const auto* nudge = std::get_if<protocol::GroupNudgeNotice>(&notice)) {
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "notice"},
            {"notice_type", "notify"},
            {"sub_type", "poke"},
            {"group_id", nudge->groupUin},
            {"user_id", nudge->operatorUin},
            {"operator_id", nudge->operatorUin},
            {"target_id", nudge->targetUin},
            {"action", nudge->action},
            {"suffix", nudge->suffix},
        });
    } else if (const auto* fnudge = std::get_if<protocol::FriendNudgeNotice>(&notice)) {
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "notice"},
            {"notice_type", "notify"},
            {"sub_type", "poke"},
            {"user_id", fnudge->operatorUin},
            {"sender_id", fnudge->operatorUin},
            {"target_id", fnudge->targetUin},
            {"action", fnudge->action},
            {"suffix", fnudge->suffix},
        });
    } else if (const auto* mute = std::get_if<protocol::GroupMuteNotice>(&notice)) {
        const uint64_t operatorUin = mute->operatorUin != 0
            ? mute->operatorUin
            : (mute->operatorUid.empty() ? 0 : client->contacts().resolveUin(mute->operatorUid));
        const uint64_t targetUin = mute->targetUin != 0
            ? mute->targetUin
            : (mute->targetUid.empty() ? 0 : client->contacts().resolveUin(mute->targetUid));
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "notice"},
            {"notice_type", "group_ban"},
            {"sub_type", mute->duration == 0 ? "lift_ban" : "ban"},
            {"group_id", mute->groupUin},
            {"operator_id", operatorUin},
            {"user_id", targetUin},
            {"duration", mute->duration},
        });
    } else if (const auto* admin = std::get_if<protocol::GroupAdminNotice>(&notice)) {
        const uint64_t targetUin = admin->targetUin != 0
            ? admin->targetUin
            : (admin->targetUid.empty() ? 0 : client->contacts().resolveUin(admin->targetUid));
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "notice"},
            {"notice_type", "group_admin"},
            {"sub_type", admin->isSet ? "set" : "unset"},
            {"group_id", admin->groupUin},
            {"user_id", targetUin},
        });
    } else if (const auto* react = std::get_if<protocol::GroupReactionNotice>(&notice)) {
        const auto msgId = client->messageStore().findIdBySeq(
            protocol::ChatType::Group, react->groupUin, react->sequence);
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "notice"},
            {"notice_type", "group_msg_emoji_like"},
            {"group_id", react->groupUin},
            {"user_id", react->operatorUin},
            {"message_id", msgId.value_or(static_cast<int64_t>(react->sequence))},
            {"is_add", react->isAdd},
            {"likes", {{{"emoji_id", react->code}, {"count", react->count}}}},
        });
    } else if (const auto* mc = std::get_if<protocol::GroupMemberChangeNotice>(&notice)) {
        std::string noticeType = mc->isIncrease ? "group_increase" : "group_decrease";
        std::string subType;
        if (mc->isIncrease) {
            subType = (mc->subType == 131) ? "invite" : "approve";
        } else {
            if (mc->subType == 3) {
                subType = "kick_me";
            } else if (mc->subType == 131) {
                subType = "kick";
            } else {
                subType = "leave";
            }
        }
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "notice"},
            {"notice_type", noticeType},
            {"sub_type", subType},
            {"group_id", mc->groupUin},
            {"user_id", mc->memberUin},
            {"operator_id", mc->operatorUin},
        });
    }
}

void EventSubscription::onRequest(const protocol::PushEvent& reqEv) {
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    if (const auto* fr = std::get_if<protocol::FriendRequestNotice>(&reqEv)) {
        broadcastEvent({
            {"time", now},
            {"self_id", meta.selfId()},
            {"post_type", "request"},
            {"request_type", "friend"},
            {"user_id", fr->sourceUin},
            {"comment", fr->message},
            {"flag", fr->sourceUid},
        });
    } else if (const auto* jr = std::get_if<protocol::GroupJoinRequestNotice>(&reqEv)) {
        const uint64_t groupUin = jr->groupUin;
        const uint64_t targetUin = jr->targetUin;
        const std::string targetUid = jr->targetUid;
        const std::string comment = jr->comment;
        const uint64_t selfId = meta.selfId();
        auto emitJoin = [weak = weak_from_this(), now, selfId, groupUin, targetUin, comment](uint64_t seq) {
            if (auto self = weak.lock(); self && self->lifetime->running.load()) {
                self->broadcastEvent({
                    {"time", now},
                    {"self_id", selfId},
                    {"post_type", "request"},
                    {"request_type", "group"},
                    {"sub_type", "add"},
                    {"group_id", groupUin},
                    {"user_id", targetUin},
                    {"comment", comment},
                    {"flag", std::to_string(groupUin) + ":" + std::to_string(seq) + ":1"},
                });
            }
        };
        if (client->session() && client->session()->isOnline()) {
            client->fetchGroupNotifications(
                20, false,
                [groupUin, targetUin, targetUid, emitJoin = std::move(emitJoin)](auto res) {
                    uint64_t seq = 0;
                    if (res.has_value()) {
                        for (const auto& item : *res) {
                            if (item.groupUin != groupUin ||
                                item.kind != protocol::BotGroupNotificationKind::JoinRequest) {
                                continue;
                            }
                            if ((!targetUid.empty() && item.targetUid == targetUid) ||
                                (targetUin != 0 && item.targetUin == targetUin)) {
                                seq = item.sequence;
                                break;
                            }
                        }
                    }
                    emitJoin(seq);
                });
        } else {
            emitJoin(0);
        }
    } else if (const auto* inv = std::get_if<protocol::GroupInviteNotice>(&reqEv)) {
        const uint64_t groupUin = inv->groupUin;
        const uint64_t targetUin = inv->targetUin;
        const std::string targetUid = inv->targetUid;
        const uint64_t selfId = meta.selfId();
        auto emitInvite = [weak = weak_from_this(), now, selfId, groupUin, targetUin](uint64_t seq) {
            if (auto self = weak.lock(); self && self->lifetime->running.load()) {
                self->broadcastEvent({
                    {"time", now},
                    {"self_id", selfId},
                    {"post_type", "request"},
                    {"request_type", "group"},
                    {"sub_type", "invite"},
                    {"group_id", groupUin},
                    {"user_id", targetUin},
                    {"comment", ""},
                    {"flag", std::to_string(groupUin) + ":" + std::to_string(seq) + ":22"},
                });
            }
        };
        if (client->session() && client->session()->isOnline()) {
            client->fetchGroupNotifications(
                20, false,
                [groupUin, targetUin, targetUid, emitInvite = std::move(emitInvite)](auto res) {
                    uint64_t seq = 0;
                    if (res.has_value()) {
                        for (const auto& item : *res) {
                            const bool isInvite =
                                item.kind == protocol::BotGroupNotificationKind::InviteSelf ||
                                item.kind == protocol::BotGroupNotificationKind::InviteOther;
                            if (item.groupUin != groupUin || !isInvite) {
                                continue;
                            }
                            if ((!targetUid.empty() && item.targetUid == targetUid) ||
                                (targetUin != 0 && item.targetUin == targetUin) || seq == 0) {
                                seq = item.sequence;
                                if ((!targetUid.empty() && item.targetUid == targetUid) ||
                                    (targetUin != 0 && item.targetUin == targetUin)) {
                                    break;
                                }
                            }
                        }
                    }
                    emitInvite(seq);
                });
        } else {
            emitInvite(0);
        }
    }
}

} // namespace deepsuki::qqnt::onebot11
