#pragma once

#include "deepsuki/qqnt/protocol/contact_services.hpp"
#include "deepsuki/qqnt/protocol/entities.hpp"
#include "deepsuki/qqnt/protocol/message_codec.hpp"
#include "deepsuki/qqnt/runtime/bot_client_callbacks.hpp"
#include "deepsuki/qqnt/runtime/contact_cache.hpp"
#include "deepsuki/qqnt/runtime/message_id_store.hpp"
#include "deepsuki/qqnt/session/bot_session.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

import deepsuki.qqnt.protocol.group_operations;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.highway_session;

namespace deepsuki::qqnt::runtime {

// High-level async QQNT runtime facade over BotSession with caching, message ID mapping,
// push routing, and typed contact/group/messaging operations.
class BotClient {
public:
    explicit BotClient(
        std::shared_ptr<session::BotSession> session,
        size_t maxMessageHistory = 50000);
    ~BotClient();
    BotClient(const BotClient&) = delete;
    BotClient& operator=(const BotClient&) = delete;

    void setCallbacks(BotClientCallbacks callbacks);
    uint64_t addListener(BotClientCallbacks callbacks);
    void removeListener(uint64_t listenerId);

    // When enabled (the default), a message whose text is exactly "#suki"
    // is answered by the runtime and is not delivered to protocol adapters.
    void setSukiCommandEnabled(bool enabled);
    [[nodiscard]] bool sukiCommandEnabled() const noexcept;

    [[nodiscard]] std::shared_ptr<session::BotSession> session() const noexcept;
    [[nodiscard]] ContactCache& contacts() noexcept;
    [[nodiscard]] const ContactCache& contacts() const noexcept;
    [[nodiscard]] MessageIdStore& messageStore() noexcept;
    [[nodiscard]] const MessageIdStore& messageStore() const noexcept;

    // Messaging
    void sendGroupMessage(
        uint64_t groupUin,
        std::vector<protocol::MessageSegment> segments,
        std::function<void(std::expected<SentMessageInfo, std::string>)> callback);

    void sendPrivateMessage(
        uint64_t userUin,
        std::vector<protocol::MessageSegment> segments,
        std::function<void(std::expected<SentMessageInfo, std::string>)> callback);

    void recallMessageById(
        int64_t messageId,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallGroupMessage(
        uint64_t groupUin,
        uint64_t sequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallPrivateMessage(
        uint64_t userUin,
        uint64_t sequence,
        uint32_t random,
        uint32_t timestamp,
        uint64_t clientSequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void setEssenceMessage(
        uint64_t groupUin,
        uint64_t sequence,
        uint32_t random,
        bool enable,
        std::function<void(std::expected<void, std::string>)> callback);

    void getGroupHistory(
        uint64_t groupUin,
        uint64_t startSequence,
        uint64_t endSequence,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    void getC2CHistory(
        uint64_t userUin,
        uint64_t startSequence,
        uint64_t endSequence,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    void getRoamHistory(
        uint64_t userUin,
        uint32_t time,
        uint32_t count,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    // Contacts, groups & notifications
    void fetchFriends(
        bool forceRefresh,
        std::function<void(std::expected<std::vector<protocol::BotFriend>, std::string>)> callback);

    void fetchGroups(
        bool forceRefresh,
        std::function<void(std::expected<std::vector<protocol::BotGroup>, std::string>)> callback);

    void fetchGroupMembers(
        uint64_t groupUin,
        bool forceRefresh,
        std::function<void(std::expected<std::vector<protocol::BotGroupMember>, std::string>)> callback);

    void fetchStranger(
        uint64_t userUin,
        std::function<void(std::expected<protocol::BotStranger, std::string>)> callback);

    // Login tickets restored from the keystore do not include the nickname.
    // A cached nickname is returned immediately; otherwise the account profile
    // request used for strangers fills it in and stores it for this process.
    void loadSelfProfile(std::function<void(std::string nickname)> callback);

    void fetchGroupExtra(
        uint64_t groupUin,
        std::function<void(std::expected<protocol::BotGroupExtra, std::string>)> callback);

    void fetchFriendRequests(
        std::function<void(std::expected<std::vector<protocol::BotFriendRequest>, std::string>)> callback);

    void fetchGroupNotifications(
        uint64_t count,
        bool filtered,
        std::function<void(std::expected<std::vector<protocol::BotGroupNotification>, std::string>)> callback);

    void setGroupNotification(
        uint64_t sequence,
        uint64_t subType,
        uint64_t groupUin,
        protocol::GroupNotificationOperate operate,
        std::string message,
        std::function<void(std::expected<void, std::string>)> callback);

    // Status & Web Credentials
    void setOnlineStatus(
        protocol::SetStatusRequest req,
        std::function<void(std::expected<protocol::SetStatusResult, std::string>)> callback);

    void fetchCookies(
        std::vector<std::string> domains,
        std::function<void(std::expected<std::map<std::string, std::string>, std::string>)> callback);

    void fetchClientKey(
        std::function<void(std::expected<protocol::ClientKeyResult, std::string>)> callback);

    // Group & social operations
    void muteGroupGlobal(
        uint64_t groupUin,
        bool isMute,
        std::function<void(std::expected<void, std::string>)> callback);

    void muteGroupMember(
        uint64_t groupUin,
        uint64_t userUin,
        uint32_t durationSeconds,
        std::function<void(std::expected<void, std::string>)> callback);

    void kickGroupMember(
        uint64_t groupUin,
        uint64_t userUin,
        bool rejectAddRequest,
        std::string reason,
        std::function<void(std::expected<void, std::string>)> callback);

    void renameGroup(
        uint64_t groupUin,
        std::string name,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupMemberCard(
        uint64_t groupUin,
        uint64_t userUin,
        std::string card,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupMemberSpecialTitle(
        uint64_t groupUin,
        uint64_t userUin,
        std::string title,
        std::function<void(std::expected<void, std::string>)> callback);

    void quitGroup(
        uint64_t groupUin,
        std::function<void(std::expected<void, std::string>)> callback);

    void transferGroupOwner(
        uint64_t groupUin,
        uint64_t newOwnerUin,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupRemark(
        uint64_t groupUin,
        std::string remark,
        std::function<void(std::expected<void, std::string>)> callback);

    void groupClockIn(
        uint64_t groupUin,
        std::function<void(std::expected<protocol::BotGroupClockInResult, std::string>)> callback);

    void sendNudge(
        uint64_t peerUin,
        uint64_t targetUin,
        bool isGroup,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupAdmin(
        uint64_t groupUin,
        uint64_t userUin,
        bool isAdmin,
        std::function<void(std::expected<void, std::string>)> callback);

    void deleteFriend(
        uint64_t userUin,
        bool block,
        std::function<void(std::expected<void, std::string>)> callback);

    void setFriendRequest(
        std::string targetUid,
        bool accept,
        std::function<void(std::expected<void, std::string>)> callback);

    void sendFriendLike(
        uint64_t userUin,
        uint32_t count,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallNudge(
        protocol::RecallNudgeRequest request,
        std::function<void(std::expected<void, std::string>)> callback);

    void fetchRKeys(
        std::function<void(std::expected<std::vector<protocol::RKeyEntry>, std::string>)> callback);

    void rememberRKeys(std::vector<protocol::RKeyEntry> keys);
    [[nodiscard]] bool hasFreshRKeys() const;
    [[nodiscard]] std::string imageDownloadUrl(std::string_view fileId, bool isGroup) const;
    void resolveImageDownloadUrl(
        bool isGroup,
        uint64_t peerUin,
        protocol::MessageSegment segment,
        std::function<void(std::string url)> callback);

    void ocrImage(
        std::string imageUrl,
        std::function<void(std::expected<protocol::OcrResult, std::string>)> callback);

    void setGroupReaction(
        uint64_t groupUin,
        uint64_t sequence,
        std::string code,
        bool isAdd,
        std::function<void(std::expected<void, std::string>)> callback);

    void setPinGroup(
        uint64_t groupUin,
        bool isPin,
        std::function<void(std::expected<void, std::string>)> callback);

    void setPinFriend(
        uint64_t userUin,
        bool isPin,
        std::function<void(std::expected<void, std::string>)> callback);

    void fetchHighwaySession(
        std::function<void(std::expected<protocol::HighwaySessionResult, std::string>)> callback);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}  // namespace deepsuki::qqnt::runtime
