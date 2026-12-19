module deepsuki.qqnt.runtime.group_actions;
import std;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.protocol.contact_services;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.group_operations;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime::detail {
namespace {

// Resolve from the existing cache first, then refresh once on a miss.
// The refresh and SSO dispatch do not keep the contact directory alive.
template <typename BuildPayload, typename Parser>
void dispatchForGroupMember(
    const std::shared_ptr<ContactDirectory>& contactDirectory,
    std::uint64_t groupUin,
    std::uint64_t userUin,
    const char* command,
    BuildPayload buildPayload,
    Parser parser,
    std::function<void(std::expected<void, std::string>)> callback) {
    std::weak_ptr<ContactDirectory> weakDirectory = contactDirectory;
    auto dispatchWithUid = [weakDirectory, userUin, command, buildPayload = std::move(buildPayload),
                            parser, callback = std::move(callback)](const std::string& uid) mutable {
        auto directory = weakDirectory.lock();
        if (!directory) return;
        if (uid.empty()) {
            if (callback) callback(std::unexpected("Cannot resolve UID for member " + std::to_string(userUin)));
            return;
        }
        dispatchTypedSso(
            directory->session,
            command,
            buildPayload(uid),
            parser,
            std::move(callback));
    };
    if (std::string uid = contactDirectory->contacts.resolveUid(userUin); !uid.empty()) {
        dispatchWithUid(uid);
        return;
    }
    contactDirectory->fetchGroupMembers(
        groupUin, false, [weakDirectory, userUin, dispatchWithUid = std::move(dispatchWithUid)](auto) mutable {
            if (auto directory = weakDirectory.lock()) {
                dispatchWithUid(directory->contacts.resolveUid(userUin));
            }
        });
}

}  // namespace

GroupActions::GroupActions(std::shared_ptr<ContactDirectory> directory)
    : directory_(std::move(directory)) {}

void GroupActions::fetchGroupExtra(
    std::uint64_t groupUin,
    std::function<void(std::expected<protocol::BotGroupExtra, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x88d_0",
        protocol::buildFetchGroupExtraOidb(groupUin),
        protocol::parseFetchGroupExtraOidb,
        std::move(callback));
}

void GroupActions::fetchGroupNotifications(
    std::uint64_t count,
    bool filtered,
    std::function<void(std::expected<std::vector<protocol::BotGroupNotification>, std::string>)> callback) {
    std::weak_ptr<ContactDirectory> weakDirectory = directory_;
    dispatchTypedSso(
        directory_->session,
        filtered ? "OidbSvcTrpcTcp.0x10c0_2" : "OidbSvcTrpcTcp.0x10c0_1",
        protocol::buildFetchGroupNotificationsOidb(count, 0, filtered),
        [weakDirectory, filtered](std::span<const std::uint8_t> data)
            -> std::expected<std::vector<protocol::BotGroupNotification>, std::string> {
            auto res = protocol::parseFetchGroupNotificationsOidb(data, filtered);
            if (res.has_value()) {
                if (auto directory = weakDirectory.lock()) {
                    for (auto& item : *res) {
                        item.targetUin = directory->contacts.resolveUin(item.targetUid);
                        item.initiatorUin = directory->contacts.resolveUin(item.initiatorUid);
                        item.operatorUin = directory->contacts.resolveUin(item.operatorUid);
                    }
                }
            }
            return res;
        },
        std::move(callback));
}

void GroupActions::setGroupNotification(
    std::uint64_t sequence,
    std::uint64_t subType,
    std::uint64_t groupUin,
    protocol::GroupNotificationOperate operate,
    std::string message,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x10c8_1",
        protocol::buildSetGroupNotificationOidb(sequence, subType, groupUin, operate, message),
        protocol::parseSetGroupNotificationOidb,
        std::move(callback));
}

void GroupActions::muteGroupGlobal(
    std::uint64_t groupUin,
    bool isMute,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x89a_0",
        protocol::buildGroupMuteGlobalOidb(groupUin, isMute),
        protocol::parseGroupMuteGlobalOidb,
        std::move(callback));
}

void GroupActions::muteGroupMember(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    std::uint32_t durationSeconds,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchForGroupMember(
        directory_, groupUin, userUin, "OidbSvcTrpcTcp.0x1253_1",
        [groupUin, durationSeconds](const std::string& uid) {
            return protocol::buildGroupMuteMemberOidb(groupUin, uid, durationSeconds);
        },
        protocol::parseGroupMuteMemberOidb,
        std::move(callback));
}

void GroupActions::kickGroupMember(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    bool rejectAddRequest,
    std::string reason,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchForGroupMember(
        directory_, groupUin, userUin, "OidbSvcTrpcTcp.0x8a0_1",
        [groupUin, rejectAddRequest, reason = std::move(reason)](const std::string& uid) {
            return protocol::buildGroupKickMemberOidb(groupUin, uid, rejectAddRequest, reason);
        },
        protocol::parseGroupKickMemberOidb,
        std::move(callback));
}

void GroupActions::renameGroup(
    std::uint64_t groupUin,
    std::string name,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x89a_15",
        protocol::buildGroupRenameOidb(groupUin, name),
        protocol::parseGroupRenameOidb,
        std::move(callback));
}

void GroupActions::setGroupMemberCard(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    std::string card,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchForGroupMember(
        directory_, groupUin, userUin, "OidbSvcTrpcTcp.0x8fc_3",
        [groupUin, card = std::move(card)](const std::string& uid) {
            return protocol::buildGroupMemberCardOidb(groupUin, uid, card);
        },
        protocol::parseGroupMemberCardOidb,
        std::move(callback));
}

void GroupActions::setGroupMemberSpecialTitle(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    std::string title,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchForGroupMember(
        directory_, groupUin, userUin, "OidbSvcTrpcTcp.0x8fc_2",
        [groupUin, title = std::move(title)](const std::string& uid) {
            return protocol::buildGroupSpecialTitleOidb(groupUin, uid, title);
        },
        protocol::parseGroupSpecialTitleOidb,
        std::move(callback));
}

void GroupActions::quitGroup(
    std::uint64_t groupUin,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x1097_1",
        protocol::buildGroupQuitOidb(groupUin),
        protocol::parseGroupQuitOidb,
        std::move(callback));
}

void GroupActions::transferGroupOwner(
    std::uint64_t groupUin,
    std::uint64_t newOwnerUin,
    std::function<void(std::expected<void, std::string>)> callback) {
    const std::uint64_t oldOwner = directory_->session ? directory_->session->uin() : 0;
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x89e_0",
        protocol::buildGroupTransferOidb(groupUin, oldOwner, newOwnerUin),
        protocol::parseGroupTransferOidb,
        std::move(callback));
}

void GroupActions::setGroupRemark(
    std::uint64_t groupUin,
    std::string remark,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0xf16_1",
        protocol::buildGroupRemarkOidb(groupUin, remark),
        protocol::parseGroupRemarkOidb,
        std::move(callback));
}

void GroupActions::groupClockIn(
    std::uint64_t groupUin,
    std::function<void(std::expected<protocol::BotGroupClockInResult, std::string>)> callback) {
    const std::uint64_t selfUin = directory_->session ? directory_->session->uin() : 0;
    const std::string ver = directory_->session ? directory_->session->clientProfile().version : std::string{};
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0xeb7_1",
        protocol::buildGroupClockInOidb(selfUin, groupUin, ver),
        protocol::parseGroupClockInOidb,
        std::move(callback));
}

void GroupActions::setGroupAdmin(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    bool isAdmin,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchForGroupMember(
        directory_, groupUin, userUin, "OidbSvcTrpcTcp.0x1096_1",
        [groupUin, isAdmin](const std::string& uid) {
            return protocol::buildSetGroupAdminOidb(groupUin, uid, isAdmin);
        },
        protocol::parseSetGroupAdminOidb,
        std::move(callback));
}

}  // namespace deepsuki::qqnt::runtime::detail
