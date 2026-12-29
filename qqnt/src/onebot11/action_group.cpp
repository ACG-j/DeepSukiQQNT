module;
#include <cstddef>
#include <cstdint>

module deepsuki.qqnt.onebot11.action_group;
import std;
import nlohmann.json;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.msf.sso_types;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.onebot11.action_params;
import deepsuki.qqnt.onebot11.action_response;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.group_at_all_quota;
import deepsuki.qqnt.protocol.group_operations;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.media_upload;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::onebot11 {

void setGroupAddRequest(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const std::string flag = getJsonString(params, "flag");
    const bool approve = getJsonBool(params, "approve", true);
    const std::string reason = getJsonString(params, "reason");
    // Flag format emitted by PushEvent: "<group_uin>:<seq>:<sub_type>"
    const size_t c1 = flag.find(':');
    const size_t c2 = (c1 == std::string::npos) ? std::string::npos : flag.find(':', c1 + 1);
    if (c1 == std::string::npos || c2 == std::string::npos) {
        finish(errResp(10002, "Invalid group request flag format"));
        return;
    }
    uint64_t groupUin = 0;
    uint64_t seq = 0;
    uint64_t subType = 1;
    (void)std::from_chars(flag.data(), flag.data() + c1, groupUin);
    (void)std::from_chars(flag.data() + c1 + 1, flag.data() + c2, seq);
    (void)std::from_chars(flag.data() + c2 + 1, flag.data() + flag.size(), subType);
    client.setGroupNotification(
        seq,
        subType,
        groupUin,
        approve ? protocol::GroupNotificationOperate::Accept : protocol::GroupNotificationOperate::Reject,
        reason,
        [finish = std::move(finish)](std::expected<void, std::string> res) {
            if (!res.has_value()) {
                finish(errResp(10003, res.error()));
                return;
            }
            finish(okResp(nullptr));
        });
}

void setGroupWholeBan(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const bool enable = getJsonBool(params, "enable", true);
    if (groupId == 0) { finish(errResp(10002, "Missing 'group_id'")); return; }
    client.muteGroupGlobal(groupId, enable, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupBan(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    const uint32_t duration = static_cast<uint32_t>(getJsonU64(params, "duration", 1800));
    if (groupId == 0 || userId == 0) { finish(errResp(10002, "Missing 'group_id' or 'user_id'")); return; }
    client.muteGroupMember(groupId, userId, duration, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupKick(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    const bool reject = getJsonBool(params, "reject_add_request", false);
    const std::string reason = getJsonString(params, "reason");
    if (groupId == 0 || userId == 0) { finish(errResp(10002, "Missing 'group_id' or 'user_id'")); return; }
    client.kickGroupMember(groupId, userId, reject, reason, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupName(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const std::string name = getJsonString(params, "group_name");
    if (groupId == 0) { finish(errResp(10002, "Missing 'group_id'")); return; }
    client.renameGroup(groupId, name, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupCard(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    const std::string card = getJsonString(params, "card");
    if (groupId == 0 || userId == 0) { finish(errResp(10002, "Missing 'group_id' or 'user_id'")); return; }
    client.setGroupMemberCard(groupId, userId, card, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupSpecialTitle(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    const std::string title = getJsonString(params, "special_title");
    if (groupId == 0 || userId == 0) { finish(errResp(10002, "Missing 'group_id' or 'user_id'")); return; }
    client.setGroupMemberSpecialTitle(groupId, userId, title, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupLeave(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0) { finish(errResp(10002, "Missing 'group_id'")); return; }
    client.quitGroup(groupId, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupRemark(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const std::string remark = getJsonString(params, "remark");
    if (groupId == 0) { finish(errResp(10002, "Missing 'group_id'")); return; }
    client.setGroupRemark(groupId, remark, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void sendGroupSign(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0) { finish(errResp(10002, "Missing 'group_id'")); return; }
    client.groupClockIn(groupId, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(
            {{"title", res->title},
             {"keep_day_text", res->keepDayText},
             {"group_rank_text", res->groupRankText},
             {"clock_in_time", res->clockInTime},
             {"detail_url", res->detailUrl}}));
    });
}

void getGroupAtAllRemain(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0 || !client.session()) { finish(errResp(10002, "Missing 'group_id'")); return; }
    msf::SsoRequestOptions opts;
    opts.command = "OidbSvcTrpcTcp.0x8a7_0";
    opts.payload = protocol::buildGroupAtAllRemainOidb(client.session()->uin(), groupId);
    opts.protocol = codec::ServiceProtocol::Protocol12;
    opts.encrypt = codec::EncryptType::D2Key;
    opts.signIfWhitelisted = true;
    client.session()->sendSsoRequest(std::move(opts), [finish = std::move(finish)](auto resp) {
        if (!resp.has_value() || resp->retcode != 0) {
            finish(errResp(10003, resp.has_value() ? "at-all query failed" : resp.error().message));
            return;
        }
        auto parsed = protocol::parseGroupAtAllRemainOidb(resp->payload);
        if (!parsed.has_value()) { finish(errResp(10003, parsed.error())); return; }
        finish(okResp({{"can_at_all", parsed->canAtAll}, {"remain_at_all_count_for_uin", parsed->remainForUin}, {"remain_at_all_count_for_group", parsed->remainForGroup}}));
    });
}

void setGroupAdmin(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    const bool enable = params.contains("enable")
                            ? getJsonBool(params, "enable", true)
                            : getJsonBool(params, "is_admin", true);
    if (groupId == 0 || userId == 0) { finish(errResp(10002, "Missing 'group_id' or 'user_id'")); return; }
    client.setGroupAdmin(groupId, userId, enable, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void setGroupOwner(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const uint64_t userId = getJsonU64(params, "user_id");
    if (groupId == 0 || userId == 0) {
        finish(errResp(10002, "Missing 'group_id' or 'user_id'"));
        return;
    }
    client.transferGroupOwner(groupId, userId, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

void getGroupShutList(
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
        [finish = std::move(finish)](auto res) {
            if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
            const auto now = static_cast<uint64_t>(std::time(nullptr));
            nlohmann::json list = nlohmann::json::array();
            for (const auto& m : *res) {
                if (m.shutUpTimestamp <= now) continue;
                const char* role = m.permission == protocol::GroupMemberPermission::Owner
                                       ? "owner"
                                       : (m.permission == protocol::GroupMemberPermission::Admin ? "admin" : "member");
                list.push_back({
                    {"group_id", m.groupUin},
                    {"user_id", m.uin},
                    {"uid", m.uid},
                    {"nickname", m.nickname},
                    {"card", m.card},
                    {"role", role},
                    {"shut_up_timestamp", m.shutUpTimestamp},
                });
            }
            finish(okResp(std::move(list)));
        });
}

void getGroupSystemMsg(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t count = std::min<uint64_t>(std::max<uint64_t>(getJsonU64(params, "count", 20), 1), 100);
    const bool filtered = getJsonBool(params, "filtered", false);
    client.fetchGroupNotifications(
        count,
        filtered,
        [finish = std::move(finish)](auto res) {
            if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
            nlohmann::json invited = nlohmann::json::array();
            nlohmann::json joined = nlohmann::json::array();
            for (const auto& item : *res) {
                const bool isInvite = item.kind == protocol::BotGroupNotificationKind::InviteSelf ||
                                      item.kind == protocol::BotGroupNotificationKind::InviteOther;
                if (!isInvite && item.kind != protocol::BotGroupNotificationKind::JoinRequest) continue;
                nlohmann::json entry = {
                    {"request_id", item.sequence},
                    {"invitor_uin", item.initiatorUin},
                    {"invitor_nick", item.initiatorUid},
                    {"group_id", item.groupUin},
                    {"group_name", item.groupName},
                    {"checked", item.state != 1},
                    {"actor", item.operatorUin},
                    {"requester_uin", item.targetUin ? item.targetUin : item.initiatorUin},
                    {"requester_nick", item.targetUid.empty() ? item.initiatorUid : item.targetUid},
                    {"message", item.comment},
                    {"suspicious", item.isFiltered},
                };
                if (isInvite) invited.push_back(std::move(entry));
                else joined.push_back(std::move(entry));
            }
            finish(okResp({{"invited_requests", std::move(invited)}, {"join_requests", std::move(joined)}}));
        });
}

void setGroupPortrait(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    const std::string file = getJsonString(params, "file");
    if (groupId == 0 || file.empty()) {
        finish(errResp(10002, "Missing 'group_id' or 'file'"));
        return;
    }
    const auto session = client.session();
    if (!session || !session->isOnline() || !session->eventLoop()) {
        finish(errResp(10003, "BotSession is not online"));
        return;
    }
    net::loadResource(session->eventLoop(), file, [session, groupId, finish = std::move(finish)](auto bytes) mutable {
        if (!bytes.has_value()) { finish(errResp(10003, bytes.error())); return; }
        runtime::uploadAvatarBytes(session, groupId, std::move(*bytes), [finish = std::move(finish)](auto res) {
            if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
            finish(okResp(nullptr));
        });
    }, session->httpProxy());
}

void setPinGroup(
    runtime::BotClient& client,
    const nlohmann::json& params,
    ActionCompletion finish) {
    const uint64_t groupId = getJsonU64(params, "group_id");
    if (groupId == 0) { finish(errResp(10002, "Missing 'group_id'")); return; }
    const bool isPin = params.contains("is_pin")
                           ? getJsonBool(params, "is_pin", true)
                           : getJsonBool(params, "pin", true);
    client.setPinGroup(groupId, isPin, [finish = std::move(finish)](auto res) {
        if (!res.has_value()) { finish(errResp(10003, res.error())); return; }
        finish(okResp(nullptr));
    });
}

} // namespace deepsuki::qqnt::onebot11
