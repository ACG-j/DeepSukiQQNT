module deepsuki.qqnt.runtime.social_actions;
import std;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.contact_services;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.sso_dispatch;
import deepsuki.qqnt.session.bot_session;

namespace deepsuki::qqnt::runtime::detail {
namespace {

// Resolve from the existing cache first, then refresh once on a miss.
// The error prefix distinguishes the pin-friend operation from other friend actions.
template <typename BuildPayload, typename Parser>
void dispatchForFriend(
    const std::shared_ptr<ContactDirectory>& contactDirectory,
    std::uint64_t userUin,
    const char* unresolvedErrorPrefix,
    const char* command,
    BuildPayload buildPayload,
    Parser parser,
    std::function<void(std::expected<void, std::string>)> callback) {
    std::weak_ptr<ContactDirectory> weakDirectory = contactDirectory;
    auto dispatchWithUid = [weakDirectory, userUin, unresolvedErrorPrefix, command,
                            buildPayload = std::move(buildPayload), parser,
                            callback = std::move(callback)](const std::string& uid) mutable {
        auto directory = weakDirectory.lock();
        if (!directory) return;
        if (uid.empty()) {
            if (callback) callback(std::unexpected(unresolvedErrorPrefix + std::to_string(userUin)));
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
    contactDirectory->fetchFriends(
        false, [weakDirectory, userUin, dispatchWithUid = std::move(dispatchWithUid)](auto) mutable {
            if (auto directory = weakDirectory.lock()) {
                dispatchWithUid(directory->contacts.resolveUid(userUin));
            }
        });
}

}  // namespace

SocialActions::SocialActions(std::shared_ptr<ContactDirectory> directory)
    : directory_(std::move(directory)) {}

void SocialActions::fetchFriendRequests(
    std::function<void(std::expected<std::vector<protocol::BotFriendRequest>, std::string>)> callback) {
    const std::string selfUid = directory_->session ? directory_->session->uid() : std::string{};
    const std::uint64_t selfUin = directory_->session ? directory_->session->uin() : 0;
    std::weak_ptr<ContactDirectory> weakDirectory = directory_;
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x5cf_11",
        protocol::buildFetchFriendRequestsOidb(selfUid),
        [weakDirectory, selfUid, selfUin](std::span<const std::uint8_t> data)
            -> std::expected<std::vector<protocol::BotFriendRequest>, std::string> {
            auto res = protocol::parseFetchFriendRequestsOidb(data);
            if (res.has_value()) {
                if (auto directory = weakDirectory.lock()) {
                    for (auto& item : *res) {
                        item.initiatorUin = (item.initiatorUid == selfUid)
                                                ? selfUin
                                                : directory->contacts.resolveUin(item.initiatorUid);
                        item.targetUin = (item.targetUid == selfUid)
                                             ? selfUin
                                             : directory->contacts.resolveUin(item.targetUid);
                    }
                }
            }
            return res;
        },
        std::move(callback));
}

void SocialActions::setOnlineStatus(
    protocol::SetStatusRequest req,
    std::function<void(std::expected<protocol::SetStatusResult, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "trpc.qq_new_tech.status_svc.StatusService.SetStatus",
        protocol::buildSetStatusRequest(req),
        protocol::parseSetStatusResponse,
        std::move(callback));
}

void SocialActions::fetchCookies(
    std::vector<std::string> domains,
    std::function<void(std::expected<std::map<std::string, std::string>, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x102a_0",
        protocol::buildFetchCookiesOidb(domains),
        protocol::parseFetchCookiesOidb,
        std::move(callback));
}

void SocialActions::fetchClientKey(
    std::function<void(std::expected<protocol::ClientKeyResult, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x102a_1",
        protocol::buildFetchClientKeyOidb(),
        protocol::parseFetchClientKeyOidb,
        std::move(callback));
}

void SocialActions::sendNudge(
    std::uint64_t peerUin,
    std::uint64_t targetUin,
    bool isGroup,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0xed3_1",
        protocol::buildNudgeOidb(peerUin, targetUin, isGroup),
        protocol::parseNudgeOidb,
        std::move(callback));
}

void SocialActions::deleteFriend(
    std::uint64_t userUin,
    bool block,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchForFriend(
        directory_, userUin, "Cannot resolve UID for user ",
        "OidbSvcTrpcTcp.0x126b_0",
        [block](const std::string& uid) {
            return protocol::buildDeleteFriendOidb(uid, block);
        },
        protocol::parseDeleteFriendOidb,
        std::move(callback));
}

void SocialActions::setFriendRequest(
    std::string targetUid,
    bool accept,
    std::function<void(std::expected<void, std::string>)> callback) {
    if (targetUid.empty()) {
        if (callback) callback(std::unexpected(std::string("Friend request uid is empty")));
        return;
    }
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0xb5d_44",
        protocol::buildSetFriendRequestOidb(targetUid, accept),
        protocol::parseSetFriendRequestOidb,
        std::move(callback));
}

void SocialActions::sendFriendLike(
    std::uint64_t userUin,
    std::uint32_t count,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchForFriend(
        directory_, userUin, "Cannot resolve UID for user ",
        "OidbSvcTrpcTcp.0x7e5_104",
        [count](const std::string& uid) {
            return protocol::buildFriendLikeOidb(uid, count);
        },
        protocol::parseFriendLikeOidb,
        std::move(callback));
}

void SocialActions::recallNudge(
    protocol::RecallNudgeRequest request,
    std::function<void(std::expected<void, std::string>)> callback) {
    auto payload = protocol::buildRecallNudgeOidb(request);
    if (!payload.has_value()) {
        if (callback) callback(std::unexpected(payload.error()));
        return;
    }
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0xf51_1",
        std::move(*payload),
        protocol::parseRecallNudgeOidb,
        std::move(callback));
}

void SocialActions::setGroupReaction(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::string code,
    bool isAdd,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        isAdd ? "OidbSvcTrpcTcp.0x9082_1" : "OidbSvcTrpcTcp.0x9082_2",
        protocol::buildGroupReactionOidb(groupUin, sequence, code, isAdd),
        protocol::parseGroupReactionOidb,
        std::move(callback));
}

void SocialActions::setPinGroup(
    std::uint64_t groupUin,
    bool isPin,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x5d6_1",
        protocol::buildPinGroupOidb(groupUin, isPin),
        protocol::parsePinOidb,
        std::move(callback));
}

void SocialActions::setPinFriend(
    std::uint64_t userUin,
    bool isPin,
    std::function<void(std::expected<void, std::string>)> callback) {
    dispatchForFriend(
        directory_, userUin, "Cannot resolve UID for friend ",
        "OidbSvcTrpcTcp.0x5d6_18",
        [isPin](const std::string& uid) {
            return protocol::buildPinFriendOidb(uid, isPin);
        },
        protocol::parsePinOidb,
        std::move(callback));
}

void SocialActions::setSelfLongNick(
    std::string longNick,
    std::function<void(std::expected<void, std::string>)> callback) {
    const std::uint64_t selfUin = directory_->session ? directory_->session->uin() : 0;
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x112a_2",
        protocol::buildSetSelfLongNickOidb(selfUin, longNick),
        protocol::parseSetSelfLongNickOidb,
        std::move(callback));
}

void SocialActions::fetchUnidirectionalFriendList(
    std::function<void(std::expected<std::string, std::string>)> callback) {
    const std::uint64_t selfUin = directory_->session ? directory_->session->uin() : 0;
    dispatchTypedSso(
        directory_->session,
        std::string(protocol::kCmdUnidirectionalFriendList),
        protocol::buildUnidirectionalFriendListOidb(selfUin),
        protocol::parseUnidirectionalFriendListOidb,
        std::move(callback));
}

void SocialActions::setProfile(
    protocol::ProfileUpdate update,
    std::function<void(std::expected<void, std::string>)> callback) {
    const std::uint64_t selfUin = directory_->session ? directory_->session->uin() : 0;
    dispatchTypedSso(
        directory_->session,
        "OidbSvcTrpcTcp.0x112a_2",
        protocol::buildSetProfileOidb(selfUin, update),
        protocol::parseSetSelfLongNickOidb,
        std::move(callback));
}

}  // namespace deepsuki::qqnt::runtime::detail
