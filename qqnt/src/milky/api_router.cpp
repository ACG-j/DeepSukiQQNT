module;
#include <atomic>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.milky.api_router;
import std;
import deepsuki.qqnt.milky.protocol_adapter;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.protocol.contact_types;

namespace deepsuki::qqnt::milky::detail {

ApiContext::ApiContext(std::shared_ptr<runtime::BotClient> bot) : client(std::move(bot)) {}

bool ApiContext::start() { return !running_.exchange(true); }

bool ApiContext::stop() {
    if (!running_.exchange(false)) return false;
    ++historyEpoch_;
    return true;
}

bool ApiContext::running() const noexcept { return running_.load(); }

HistoryRequest::HistoryRequest(const std::shared_ptr<ApiContext>& context)
    : context_(context), epoch_(context->historyEpoch_.load()) {}

std::shared_ptr<ApiContext> HistoryRequest::lock() const {
    auto context = context_.lock();
    if (!context || !context->running() || context->historyEpoch_.load() != epoch_) return {};
    return context;
}

void dispatchApi(
    const std::shared_ptr<ApiContext>& context,
    const std::string& name,
    const nlohmann::json& req,
    std::function<void(nlohmann::json)> reply) {
    const auto& client = context->client;
    if (!client) {
        reply(milkyErr(-500, "BotClient is not configured"));
        return;
    }

    auto voidDone = [reply](std::expected<void, std::string> res) {
        reply(res.has_value() ? milkyOk(nlohmann::json::object()) : milkyErr(-500, res.error()));
    };

    if (name == "get_login_info") {
        if (!client->session() || client->session()->uin() == 0) {
            reply(milkyErr(-500, "BotSession not authenticated"));
            return;
        }
        const auto uin = client->session()->uin();
        client->loadSelfProfile([reply, uin](std::string nick) {
            reply(milkyOk({{"uin", uin}, {"nickname", std::move(nick)}}));
        });
        return;
    }

    if (name == "send_private_message" || name == "send_group_message") {
        auto segs = parseMilkyOutgoingSegments(req.contains("message") ? req.at("message") : nlohmann::json{});
        if (!segs.has_value()) {
            reply(milkyErr(-400, segs.error()));
            return;
        }
        if (name == "send_group_message") {
            const uint64_t groupId = jU64(req, "group_id");
            if (groupId == 0) { reply(milkyErr(-400, "Missing group_id")); return; }
            client->sendGroupMessage(groupId, std::move(*segs), [reply](auto res) {
                if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
                reply(milkyOk({
                    {"message_seq", res->protocolResult.sequence},
                    {"time", res->protocolResult.timestamp},
                }));
            });
        } else {
            const uint64_t userId = jU64(req, "user_id");
            if (userId == 0) { reply(milkyErr(-400, "Missing user_id")); return; }
            client->sendPrivateMessage(userId, std::move(*segs), [reply](auto res) {
                if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
                reply(milkyOk({
                    {"message_seq", res->protocolResult.clientSequence},
                    {"time", res->protocolResult.timestamp},
                }));
            });
        }
        return;
    }

    if (name == "recall_group_message") {
        client->recallGroupMessage(jU64(req, "group_id"), jU64(req, "message_seq"), voidDone);
        return;
    }

    if (name == "get_history_messages") {
        const std::string scene = jStr(req, "message_scene");
        const uint64_t peerId = jU64(req, "peer_id");
        const uint64_t limit = std::min<uint64_t>(std::max<uint64_t>(jU64(req, "limit", 20), 1), 100);
        if (scene != "group" || peerId == 0) {
            reply(milkyErr(-400, "Only 'group' history with valid 'peer_id' is supported without start_message_seq"));
            return;
        }
        const HistoryRequest request(context);
        auto fetchWithEnd = [request, peerId, limit, reply](uint64_t endSeq) {
            auto self = request.lock();
            if (!self) return;
            const uint64_t startSeq = (endSeq >= limit) ? (endSeq - limit + 1) : 1;
            self->client->getGroupHistory(peerId, startSeq, endSeq, [request, reply](auto res) {
                if (!request.lock()) return;
                if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
                nlohmann::json arr = nlohmann::json::array();
                uint64_t minSeq = UINT64_MAX;
                for (const auto& m : *res) {
                    minSeq = std::min(minSeq, m.sequence);
                    arr.push_back(toMilkyIncomingMessage(m));
                }
                nlohmann::json nextSeq = nullptr;
                if (minSeq != UINT64_MAX && minSeq > 1) {
                    nextSeq = minSeq - 1;
                }
                reply(milkyOk({{"messages", std::move(arr)}, {"next_message_seq", nextSeq}}));
            });
        };
        if (req.contains("start_message_seq") && !req.at("start_message_seq").is_null()) {
            fetchWithEnd(jU64(req, "start_message_seq"));
        } else {
            client->fetchGroupExtra(peerId, [request, fetchWithEnd, reply](auto res) {
                if (!request.lock()) return;
                if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
                fetchWithEnd(res->latestMessageSeq);
            });
        }
        return;
    }

    if (name == "get_friend_list") {
        client->fetchFriends(jBool(req, "no_cache", false), [reply](auto res) {
            if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& f : *res) {
                arr.push_back({{"user_id", f.uin}, {"nickname", f.nickname}, {"remark", f.remark}});
            }
            reply(milkyOk({{"friends", std::move(arr)}}));
        });
        return;
    }

    if (name == "get_friend_info") {
        const uint64_t userId = jU64(req, "user_id");
        client->fetchFriends(jBool(req, "no_cache", false), [userId, reply](auto res) {
            if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
            for (const auto& f : *res) {
                if (f.uin == userId) {
                    reply(milkyOk({{"friend", {{"user_id", f.uin}, {"nickname", f.nickname}, {"remark", f.remark}}}}));
                    return;
                }
            }
            reply(milkyErr(404, "Friend not found"));
        });
        return;
    }

    if (name == "get_group_list") {
        client->fetchGroups(jBool(req, "no_cache", false), [reply](auto res) {
            if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& g : *res) {
                arr.push_back({
                    {"group_id", g.groupUin},
                    {"group_name", g.groupName},
                    {"member_count", g.memberCount},
                    {"max_member_count", g.maxMemberCount},
                });
            }
            reply(milkyOk({{"groups", std::move(arr)}}));
        });
        return;
    }

    if (name == "get_group_info") {
        const uint64_t groupId = jU64(req, "group_id");
        client->fetchGroups(jBool(req, "no_cache", false), [groupId, reply](auto res) {
            if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
            for (const auto& g : *res) {
                if (g.groupUin == groupId) {
                    reply(milkyOk({{"group", {
                        {"group_id", g.groupUin},
                        {"group_name", g.groupName},
                        {"member_count", g.memberCount},
                        {"max_member_count", g.maxMemberCount},
                    }}}));
                    return;
                }
            }
            reply(milkyErr(404, "Group not found"));
        });
        return;
    }

    if (name == "get_group_member_list") {
        const uint64_t groupId = jU64(req, "group_id");
        client->fetchGroupMembers(groupId, jBool(req, "no_cache", false), [reply](auto res) {
            if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& m : *res) {
                arr.push_back({
                    {"group_id", m.groupUin},
                    {"user_id", m.uin},
                    {"nickname", m.nickname},
                    {"card", m.card},
                    {"title", m.specialTitle},
                    {"level", m.level},
                });
            }
            reply(milkyOk({{"members", std::move(arr)}}));
        });
        return;
    }

    if (name == "get_group_member_info") {
        const uint64_t groupId = jU64(req, "group_id");
        const uint64_t userId = jU64(req, "user_id");
        client->fetchGroupMembers(groupId, jBool(req, "no_cache", false), [userId, reply](auto res) {
            if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
            for (const auto& m : *res) {
                if (m.uin == userId) {
                    reply(milkyOk({{"member", {
                        {"group_id", m.groupUin},
                        {"user_id", m.uin},
                        {"nickname", m.nickname},
                        {"card", m.card},
                        {"title", m.specialTitle},
                        {"level", m.level},
                    }}}));
                    return;
                }
            }
            reply(milkyErr(404, "Group member not found"));
        });
        return;
    }

    if (name == "set_group_essence_message") {
        client->setEssenceMessage(jU64(req, "group_id"), jU64(req, "message_seq"), 0, jBool(req, "is_set", true), voidDone);
        return;
    }

    if (name == "set_group_name") {
        client->renameGroup(jU64(req, "group_id"), jStr(req, "new_group_name"), voidDone);
        return;
    }
    if (name == "set_group_member_card") {
        client->setGroupMemberCard(jU64(req, "group_id"), jU64(req, "user_id"), jStr(req, "card"), voidDone);
        return;
    }
    if (name == "set_group_member_special_title") {
        client->setGroupMemberSpecialTitle(jU64(req, "group_id"), jU64(req, "user_id"), jStr(req, "special_title"), voidDone);
        return;
    }
    if (name == "set_group_member_mute") {
        client->muteGroupMember(jU64(req, "group_id"), jU64(req, "user_id"), static_cast<uint32_t>(jU64(req, "duration", 0)), voidDone);
        return;
    }
    if (name == "set_group_whole_mute") {
        client->muteGroupGlobal(jU64(req, "group_id"), jBool(req, "is_mute", true), voidDone);
        return;
    }
    if (name == "kick_group_member") {
        client->kickGroupMember(jU64(req, "group_id"), jU64(req, "user_id"), jBool(req, "reject_add_request", false), jStr(req, "reason"), voidDone);
        return;
    }
    if (name == "quit_group") {
        client->quitGroup(jU64(req, "group_id"), voidDone);
        return;
    }
    if (name == "send_group_message_reaction") {
        client->setGroupReaction(jU64(req, "group_id"), jU64(req, "message_seq"), jStr(req, "reaction"), jBool(req, "is_add", true), voidDone);
        return;
    }
    if (name == "send_group_nudge") {
        client->sendNudge(jU64(req, "group_id"), jU64(req, "user_id"), true, voidDone);
        return;
    }
    if (name == "send_friend_nudge") {
        const uint64_t uid = jU64(req, "user_id");
        client->sendNudge(uid, uid, false, voidDone);
        return;
    }
    if (name == "get_group_notifications") {
        client->fetchGroupNotifications(jU64(req, "limit", 20), jBool(req, "is_filtered", false), [reply](auto res) {
            if (!res.has_value()) { reply(milkyErr(-500, res.error())); return; }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& n : *res) {
                arr.push_back({
                    {"notification_seq", n.sequence},
                    {"group_id", n.groupUin},
                    {"target_user_id", n.targetUin},
                    {"comment", n.comment},
                    {"state", n.state},
                    {"type", n.subType},
                });
            }
            reply(milkyOk({{"notifications", std::move(arr)}}));
        });
        return;
    }
    if (name == "accept_group_request" || name == "reject_group_request") {
        const auto op = (name == "accept_group_request")
                            ? protocol::GroupNotificationOperate::Accept
                            : protocol::GroupNotificationOperate::Reject;
        client->setGroupNotification(jU64(req, "notification_seq"), jU64(req, "notification_type", 1), jU64(req, "group_id"), op, jStr(req, "reason"), voidDone);
        return;
    }

    reply(milkyErr(404, "Unsupported Milky API: " + name));
}

} // namespace deepsuki::qqnt::milky::detail
