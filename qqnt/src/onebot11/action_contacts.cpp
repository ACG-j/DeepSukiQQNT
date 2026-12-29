module;
#include <cstdint>

module deepsuki.qqnt.onebot11.action_contacts;
import std;
import nlohmann.json;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;

namespace deepsuki::qqnt::onebot11 {

namespace {

std::string genderToOb11(protocol::BotGender g) {
    switch (g) {
        case protocol::BotGender::Male:
            return "male";
        case protocol::BotGender::Female:
            return "female";
        default:
            return "unknown";
    }
}

std::string roleToOb11(protocol::GroupMemberPermission perm) {
    switch (perm) {
        case protocol::GroupMemberPermission::Owner:
            return "owner";
        case protocol::GroupMemberPermission::Admin:
            return "admin";
        default:
            return "member";
    }
}

} // namespace

void getFriendList(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const bool noCache = getJsonBool(params, "no_cache", false);
    client.fetchFriends(
        noCache,
        [finish = std::move(finish)](
            std::expected<std::vector<protocol::BotFriend>, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& f : *res) {
                arr.push_back({
                    {"user_id", f.uin},
                    {"nickname", f.nickname},
                    {"remark", f.remark},
                });
            }
            finish(okResp(std::move(arr)));
        });
}

void getFriendsWithCategory(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const bool noCache = getJsonBool(params, "no_cache", false);
    client.fetchFriends(
        noCache,
        [&client, finish = std::move(finish)](
            std::expected<std::vector<protocol::BotFriend>, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            auto categories = client.contacts().friendCategories();
            std::sort(categories.begin(), categories.end(),
                      [](const auto& a, const auto& b) {
                          return a.sortId != b.sortId ? a.sortId < b.sortId : a.id < b.id;
                      });
            std::unordered_map<std::int32_t, nlohmann::json> grouped;
            std::vector<std::int32_t> order;
            for (const auto& cat : categories) {
                order.push_back(cat.id);
                grouped[cat.id] = {
                    {"categoryId", cat.id},
                    {"categoryName", cat.name},
                    {"categoryMbCount", cat.memberCount},
                    {"onlineCount", 0},
                    {"buddyList", nlohmann::json::array()},
                };
            }
            for (const auto& f : *res) {
                auto [it, inserted] = grouped.try_emplace(f.categoryId, nlohmann::json{
                    {"categoryId", f.categoryId},
                    {"categoryName", f.categoryId == 0 ? "我的好友" : std::to_string(f.categoryId)},
                    {"categoryMbCount", 0},
                    {"onlineCount", 0},
                    {"buddyList", nlohmann::json::array()},
                });
                if (inserted) order.push_back(f.categoryId);
                it->second["buddyList"].push_back({
                    {"user_id", f.uin},
                    {"nickname", f.nickname},
                    {"remark", f.remark},
                    {"qid", f.qid},
                    {"longNick", f.signature},
                    {"sex", genderToOb11(f.gender)},
                    {"age", f.age},
                });
            }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto id : order) {
                auto& entry = grouped[id];
                entry["categoryMbCount"] = entry["buddyList"].size();
                arr.push_back(std::move(entry));
            }
            finish(okResp(std::move(arr)));
        });
}

void getGroupList(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const bool noCache = getJsonBool(params, "no_cache", false);
    client.fetchGroups(
        noCache,
        [finish = std::move(finish)](
            std::expected<std::vector<protocol::BotGroup>, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& g : *res) {
                arr.push_back({
                    {"group_id", g.groupUin},
                    {"group_name", g.groupName},
                    {"member_count", g.memberCount},
                    {"max_member_count", g.maxMemberCount},
                });
            }
            finish(okResp(std::move(arr)));
        });
}

void getGroupInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const bool noCache = getJsonBool(params, "no_cache", false);
    if (groupId == 0) {
        finish(errResp(10002, "Missing or invalid 'group_id'"));
        return;
    }
    client.fetchGroups(
        noCache,
        [groupId, finish = std::move(finish)](
            std::expected<std::vector<protocol::BotGroup>, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            for (const auto& g : *res) {
                if (g.groupUin == groupId) {
                    finish(okResp(
                        {{"group_id", g.groupUin},
                         {"group_name", g.groupName},
                         {"member_count", g.memberCount},
                         {"max_member_count", g.maxMemberCount}}));
                    return;
                }
            }
            finish(errResp(10004, "Group not found"));
        });
}

void getGroupMemberList(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const bool noCache = getJsonBool(params, "no_cache", false);
    if (groupId == 0) {
        finish(errResp(10002, "Missing or invalid 'group_id'"));
        return;
    }
    client.fetchGroupMembers(
        groupId,
        noCache,
        [finish = std::move(finish)](
            std::expected<std::vector<protocol::BotGroupMember>, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            nlohmann::json arr = nlohmann::json::array();
            for (const auto& m : *res) {
                arr.push_back({
                    {"group_id", m.groupUin},
                    {"user_id", m.uin},
                    {"nickname", m.nickname},
                    {"card", m.card},
                    {"sex", "unknown"},
                    {"age", 0},
                    {"join_time", m.joinTime},
                    {"last_sent_time", m.lastMsgTime},
                    {"level", std::to_string(m.level)},
                    {"role", roleToOb11(m.permission)},
                    {"title", m.specialTitle},
                    {"shut_up_timestamp", m.shutUpTimestamp},
                });
            }
            finish(okResp(std::move(arr)));
        });
}

void getGroupMemberInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    const bool noCache = getJsonBool(params, "no_cache", false);
    if (groupId == 0 || userId == 0) {
        finish(errResp(10002, "Missing 'group_id' or 'user_id'"));
        return;
    }
    client.fetchGroupMembers(
        groupId,
        noCache,
        [userId, finish = std::move(finish)](
            std::expected<std::vector<protocol::BotGroupMember>, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            for (const auto& m : *res) {
                if (m.uin == userId) {
                    finish(okResp(
                        {{"group_id", m.groupUin},
                         {"user_id", m.uin},
                         {"nickname", m.nickname},
                         {"card", m.card},
                         {"sex", "unknown"},
                         {"age", 0},
                         {"join_time", m.joinTime},
                         {"last_sent_time", m.lastMsgTime},
                         {"level", std::to_string(m.level)},
                         {"role", roleToOb11(m.permission)},
                         {"title", m.specialTitle},
                         {"shut_up_timestamp", m.shutUpTimestamp}}));
                    return;
                }
            }
            finish(errResp(10004, "Group member not found"));
        });
}

void getStrangerInfo(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t userId = getJsonU64(params, "user_id");
    if (userId == 0) {
        finish(errResp(10002, "Missing or invalid 'user_id'"));
        return;
    }
    client.fetchStranger(
        userId,
        [finish = std::move(finish)](
            std::expected<protocol::BotStranger, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            finish(okResp(
                {{"user_id", res->uin},
                 {"nickname", res->nickname},
                 {"sex", genderToOb11(res->gender)},
                 {"age", res->age},
                 {"qid", res->qid},
                 {"level", res->level}}));
        });
}

void deleteFriend(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t userId = getJsonU64(params, "user_id");
    const bool block = params.contains("block")
                           ? getJsonBool(params, "block", false)
                           : getJsonBool(params, "temp_block", false);
    if (userId == 0) { finish(errResp(10002, "Missing 'user_id'")); return; }
    client.deleteFriend(userId, block, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setFriendAddRequest(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    std::string uid = getJsonString(params, "flag");
    if (uid.empty()) uid = getJsonString(params, "user_uid");
    if (uid.empty()) uid = client.contacts().resolveUid(getJsonU64(params, "user_id"));
    const bool approve = getJsonBool(params, "approve", true);
    if (uid.empty()) { finish(errResp(10002, "Missing friend request uid")); return; }
    client.setFriendRequest(std::move(uid), approve, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void getUnidirectionalFriendList(
    runtime::BotClient& client,
    ActionCompletion finish) {
    client.fetchUnidirectionalFriendList([finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        const auto parsed = nlohmann::json::parse(*res, nullptr, false);
        if (!parsed.is_object()) {
            finish(errResp(10003, "Invalid unidirectional friend list JSON response"));
            return;
        }
        if (const int code = parsed.value("ErrorCode", 0); code != 0) {
            finish(errResp(10003, "Unidirectional friend list rejected (ErrorCode=" + std::to_string(code) + ")"));
            return;
        }
        nlohmann::json list = nlohmann::json::array();
        if (parsed.contains("rpt_block_list") && parsed.at("rpt_block_list").is_array()) {
            list = parsed.at("rpt_block_list");
        }
        finish(okResp(std::move(list)));
    });
}

void getRecentContact(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::size_t rawCount = static_cast<std::size_t>(getJsonU64(params, "count", 10));
    const std::size_t count = std::clamp<std::size_t>(rawCount == 0 ? 10 : rawCount, 1, 200);
    const auto recents = client.messageStore().recentConversations(count);
    nlohmann::json out = nlohmann::json::array();
    for (const auto& rec : recents) {
        const bool isGroup = rec.chatType == protocol::ChatType::Group;
        std::string peerName = rec.senderName;
        std::string remark;
        if (isGroup) {
            if (auto g = client.contacts().findGroup(rec.peerUin)) {
                peerName = g->groupName;
                remark = g->remark;
            }
        } else {
            if (auto f = client.contacts().findFriend(rec.peerUin)) {
                peerName = f->nickname;
                remark = f->remark;
            }
        }
        std::string preview;
        for (const auto& seg : rec.segments) {
            if (seg.kind == protocol::SegmentKind::Text) preview += seg.text;
        }
        out.push_back({
            {"peerUin", std::to_string(rec.peerUin)},
            {"remark", std::move(remark)},
            {"msgTime", std::to_string(rec.timestamp)},
            {"chatType", isGroup ? 2 : 1},
            {"msgId", std::to_string(rec.messageId)},
            {"peerName", std::move(peerName)},
            {"lastestMsg", {
                {"message_id", rec.messageId},
                {"sender_id", rec.senderUin},
                {"time", rec.timestamp},
                {"text", std::move(preview)},
            }},
        });
    }
    finish(okResp(std::move(out)));
}

void setPinFriend(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t userId = getJsonU64(params, "user_id");
    if (userId == 0) { finish(errResp(10002, "Missing 'user_id'")); return; }
    const bool isPin = params.contains("is_pin")
                           ? getJsonBool(params, "is_pin", true)
                           : getJsonBool(params, "pin", true);
    client.setPinFriend(userId, isPin, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void getFriendRequests(
    runtime::BotClient& client,
    ActionCompletion finish) {
    client.fetchFriendRequests([finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        nlohmann::json list = nlohmann::json::array();
        for (const auto& item : *res) {
            list.push_back({
                {"flag", item.initiatorUid},
                {"uin", std::to_string(item.initiatorUin)},
                {"user_id", item.initiatorUin},
                {"uid", item.initiatorUid},
                {"target_uin", item.targetUin},
                {"target_uid", item.targetUid},
                {"msg", item.message},
                {"comment", item.message},
                {"source", item.source},
                {"time", item.timestamp},
                {"state", item.state},
                {"filtered", item.isFiltered},
            });
        }
        finish(okResp(std::move(list)));
    });
}

} // namespace deepsuki::qqnt::onebot11
