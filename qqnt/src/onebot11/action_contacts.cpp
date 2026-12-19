module;
#include <cstdint>
#include <nlohmann/json.hpp>

module deepsuki.qqnt.onebot11.action_contacts;
import std;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;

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

} // namespace deepsuki::qqnt::onebot11
