module;
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.group_operations;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;

export namespace deepsuki::qqnt::runtime {

// High-level async QQNT runtime facade over BotSession with caching, message ID mapping,
// push routing, and typed contact/group/messaging operations.
class BotClient {
public:
    explicit BotClient(
        std::shared_ptr<session::BotSession> session,
        std::size_t maxMessageHistory = 50000);
    ~BotClient();
    BotClient(const BotClient&) = delete;
    BotClient& operator=(const BotClient&) = delete;

    void setCallbacks(BotClientCallbacks callbacks);
    std::uint64_t addListener(BotClientCallbacks callbacks);
    void removeListener(std::uint64_t listenerId);

    // When enabled (the default), a message whose text is exactly "#suki"
    // is answered by the runtime and is not delivered to protocol adapters.
    void setSukiCommandEnabled(bool enabled);
    [[nodiscard]] bool sukiCommandEnabled() const noexcept;
    void setFlashSaveDir(std::string dir);
    [[nodiscard]] std::string flashSaveDir() const;

    [[nodiscard]] std::shared_ptr<session::BotSession> session() const noexcept;
    [[nodiscard]] ContactCache& contacts() noexcept;
    [[nodiscard]] const ContactCache& contacts() const noexcept;
    [[nodiscard]] MessageIdStore& messageStore() noexcept;
    [[nodiscard]] const MessageIdStore& messageStore() const noexcept;

    // Messaging
    void sendGroupMessage(
        std::uint64_t groupUin,
        std::vector<protocol::MessageSegment> segments,
        std::function<void(std::expected<SentMessageInfo, std::string>)> callback);

    void sendPrivateMessage(
        std::uint64_t userUin,
        std::vector<protocol::MessageSegment> segments,
        std::function<void(std::expected<SentMessageInfo, std::string>)> callback);

    void recallMessageById(
        std::int64_t messageId,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallGroupMessage(
        std::uint64_t groupUin,
        std::uint64_t sequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallPrivateMessage(
        std::uint64_t userUin,
        std::uint64_t sequence,
        std::uint32_t random,
        std::uint32_t timestamp,
        std::uint64_t clientSequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void setEssenceMessage(
        std::uint64_t groupUin,
        std::uint64_t sequence,
        std::uint32_t random,
        bool enable,
        std::function<void(std::expected<void, std::string>)> callback);

    void markMessageReadById(
        std::int64_t messageId,
        std::function<void(std::expected<void, std::string>)> callback);

    void markGroupMessagesRead(
        std::uint64_t groupUin,
        std::uint64_t sequence,
        std::function<void(std::expected<void, std::string>)> callback);

    void markPrivateMessagesRead(
        std::uint64_t userUin,
        std::uint64_t sequence,
        std::uint64_t timestamp,
        std::function<void(std::expected<void, std::string>)> callback);

    void getGroupHistory(
        std::uint64_t groupUin,
        std::uint64_t startSequence,
        std::uint64_t endSequence,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    void getC2CHistory(
        std::uint64_t userUin,
        std::uint64_t startSequence,
        std::uint64_t endSequence,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    void getRoamHistory(
        std::uint64_t userUin,
        std::uint32_t time,
        std::uint32_t count,
        std::function<void(std::expected<std::vector<protocol::BotMessage>, std::string>)> callback);

    // Contacts, groups & notifications
    void fetchFriends(
        bool forceRefresh,
        std::function<void(std::expected<std::vector<protocol::BotFriend>, std::string>)> callback);

    void fetchGroups(
        bool forceRefresh,
        std::function<void(std::expected<std::vector<protocol::BotGroup>, std::string>)> callback);

    void fetchGroupMembers(
        std::uint64_t groupUin,
        bool forceRefresh,
        std::function<void(std::expected<std::vector<protocol::BotGroupMember>, std::string>)> callback);

    void fetchStranger(
        std::uint64_t userUin,
        std::function<void(std::expected<protocol::BotStranger, std::string>)> callback);

    // Login tickets restored from the keystore do not include the nickname.
    // A cached nickname is returned immediately; otherwise the account profile
    // request used for strangers fills it in and stores it for this process.
    void loadSelfProfile(std::function<void(std::string nickname)> callback);

    void fetchGroupExtra(
        std::uint64_t groupUin,
        std::function<void(std::expected<protocol::BotGroupExtra, std::string>)> callback);

    void fetchFriendRequests(
        std::function<void(std::expected<std::vector<protocol::BotFriendRequest>, std::string>)> callback);

    void fetchGroupNotifications(
        std::uint64_t count,
        bool filtered,
        std::function<void(std::expected<std::vector<protocol::BotGroupNotification>, std::string>)> callback);

    void setGroupNotification(
        std::uint64_t sequence,
        std::uint64_t subType,
        std::uint64_t groupUin,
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
        std::uint64_t groupUin,
        bool isMute,
        std::function<void(std::expected<void, std::string>)> callback);

    void muteGroupMember(
        std::uint64_t groupUin,
        std::uint64_t userUin,
        std::uint32_t durationSeconds,
        std::function<void(std::expected<void, std::string>)> callback);

    void kickGroupMember(
        std::uint64_t groupUin,
        std::uint64_t userUin,
        bool rejectAddRequest,
        std::string reason,
        std::function<void(std::expected<void, std::string>)> callback);

    void renameGroup(
        std::uint64_t groupUin,
        std::string name,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupMemberCard(
        std::uint64_t groupUin,
        std::uint64_t userUin,
        std::string card,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupMemberSpecialTitle(
        std::uint64_t groupUin,
        std::uint64_t userUin,
        std::string title,
        std::function<void(std::expected<void, std::string>)> callback);

    void quitGroup(
        std::uint64_t groupUin,
        std::function<void(std::expected<void, std::string>)> callback);

    void transferGroupOwner(
        std::uint64_t groupUin,
        std::uint64_t newOwnerUin,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupRemark(
        std::uint64_t groupUin,
        std::string remark,
        std::function<void(std::expected<void, std::string>)> callback);

    void groupClockIn(
        std::uint64_t groupUin,
        std::function<void(std::expected<protocol::BotGroupClockInResult, std::string>)> callback);

    void sendNudge(
        std::uint64_t peerUin,
        std::uint64_t targetUin,
        bool isGroup,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupAdmin(
        std::uint64_t groupUin,
        std::uint64_t userUin,
        bool isAdmin,
        std::function<void(std::expected<void, std::string>)> callback);

    void deleteFriend(
        std::uint64_t userUin,
        bool block,
        std::function<void(std::expected<void, std::string>)> callback);

    void setFriendRequest(
        std::string targetUid,
        bool accept,
        std::function<void(std::expected<void, std::string>)> callback);

    void sendFriendLike(
        std::uint64_t userUin,
        std::uint32_t count,
        std::function<void(std::expected<void, std::string>)> callback);

    void recallNudge(
        protocol::RecallNudgeRequest request,
        std::function<void(std::expected<void, std::string>)> callback);

    void setSelfLongNick(
        std::string longNick,
        std::function<void(std::expected<void, std::string>)> callback);

    void fetchUnidirectionalFriendList(
        std::function<void(std::expected<std::string, std::string>)> callback);

    void setProfile(
        protocol::ProfileUpdate update,
        std::function<void(std::expected<void, std::string>)> callback);

    void requestPttTrans(
        const protocol::PttTransRequest& req,
        std::function<void(std::expected<protocol::PttTransResult, std::string>)> callback);

    void fetchRKeys(
        std::function<void(std::expected<std::vector<protocol::RKeyEntry>, std::string>)> callback);

    void rememberRKeys(std::vector<protocol::RKeyEntry> keys);
    [[nodiscard]] bool hasFreshRKeys() const;
    [[nodiscard]] std::string imageDownloadUrl(std::string_view fileId, bool isGroup) const;
    void resolveImageDownloadUrl(
        bool isGroup,
        std::uint64_t peerUin,
        protocol::MessageSegment segment,
        std::function<void(std::string url)> callback);
    void resolveRecordDownloadUrl(
        bool isGroup,
        std::uint64_t peerUin,
        protocol::MessageSegment segment,
        std::function<void(std::string url)> callback);
    void resolveVideoDownloadUrl(
        bool isGroup,
        std::uint64_t peerUin,
        protocol::MessageSegment segment,
        std::function<void(std::string url)> callback);
    void resolveFileDownloadUrl(
        std::string fileId,
        std::string fileHash,
        std::string fileName,
        std::function<void(std::string url)> callback);
    void downloadMediaUrl(
        std::string url,
        std::function<void(std::expected<std::vector<std::uint8_t>, std::string>)> callback);

    void ocrImage(
        std::string imageUrl,
        std::function<void(std::expected<protocol::OcrResult, std::string>)> callback);

    void setGroupReaction(
        std::uint64_t groupUin,
        std::uint64_t sequence,
        std::string code,
        bool isAdd,
        std::function<void(std::expected<void, std::string>)> callback);

    void setPinGroup(
        std::uint64_t groupUin,
        bool isPin,
        std::function<void(std::expected<void, std::string>)> callback);

    void setPinFriend(
        std::uint64_t userUin,
        bool isPin,
        std::function<void(std::expected<void, std::string>)> callback);

    void fetchHighwaySession(
        std::function<void(std::expected<protocol::HighwaySessionResult, std::string>)> callback);

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}  // namespace deepsuki::qqnt::runtime
