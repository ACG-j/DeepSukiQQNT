#include "deepsuki/qqnt/runtime/bot_client.hpp"

#include "client_events.hpp"
#include "message_sender.hpp"
#include "message_history.hpp"
#include "contact_directory.hpp"
#include "group_actions.hpp"
#include "social_actions.hpp"
#include "media_access.hpp"

#include <stop_token>
#include <utility>

namespace deepsuki::qqnt::runtime {

namespace {

template <typename T>
using Completion = std::function<void(std::expected<T, std::string>)>;

}  // namespace

// One set of caches and one outbound sequence per client. The facade owns the
// stop source; it detaches from the caller's session without shutting it down.
struct BotClient::Impl {
    std::stop_source stop;
    std::shared_ptr<detail::ContactDirectory> directory;
    std::shared_ptr<MessageIdStore> store;
    std::shared_ptr<detail::MessageSender> sender;
    std::shared_ptr<detail::MediaAccess> media;
    std::shared_ptr<detail::ClientEvents> events;
    detail::MessageHistory history;
    detail::GroupActions groups;
    detail::SocialActions social;

    Impl(std::shared_ptr<session::BotSession> session, size_t maxMessageHistory)
        : directory(std::make_shared<detail::ContactDirectory>(session, stop.get_token())),
          store(std::make_shared<MessageIdStore>(maxMessageHistory)),
          sender(std::make_shared<detail::MessageSender>(directory, store, stop.get_token())),
          media(std::make_shared<detail::MediaAccess>(std::move(session))),
          events(std::make_shared<detail::ClientEvents>(directory, store, sender, media, stop.get_token())),
          history(directory, store), groups(directory), social(directory) {}
};

BotClient::BotClient(
    std::shared_ptr<session::BotSession> session,
    size_t maxMessageHistory)
    : impl_(std::make_shared<Impl>(std::move(session), maxMessageHistory)) {
    impl_->events->attach();
}

BotClient::~BotClient() {
    impl_->stop.request_stop();
    if (auto bot = session()) bot->setCallbacks({});
}

std::shared_ptr<session::BotSession> BotClient::session() const noexcept { return impl_->directory->session; }
ContactCache& BotClient::contacts() noexcept { return impl_->directory->contacts; }
const ContactCache& BotClient::contacts() const noexcept { return impl_->directory->contacts; }
MessageIdStore& BotClient::messageStore() noexcept { return *impl_->store; }
const MessageIdStore& BotClient::messageStore() const noexcept { return *impl_->store; }

void BotClient::setCallbacks(BotClientCallbacks callbacks) {
    impl_->events->setCallbacks(std::move(callbacks));
}

uint64_t BotClient::addListener(BotClientCallbacks callbacks) {
    return impl_->events->addListener(std::move(callbacks));
}

void BotClient::removeListener(uint64_t listenerId) {
    impl_->events->removeListener(listenerId);
}

void BotClient::setSukiCommandEnabled(bool enabled) {
    impl_->events->setSukiCommandEnabled(enabled);
}

bool BotClient::sukiCommandEnabled() const noexcept {
    return impl_->events->sukiCommandEnabled();
}

void BotClient::sendGroupMessage(
    uint64_t groupUin,
    std::vector<protocol::MessageSegment> segments,
    Completion<SentMessageInfo> callback) {
    impl_->sender->sendGroupMessage(groupUin, std::move(segments), std::move(callback));
}

void BotClient::sendPrivateMessage(
    uint64_t userUin,
    std::vector<protocol::MessageSegment> segments,
    Completion<SentMessageInfo> callback) {
    impl_->sender->sendPrivateMessage(userUin, std::move(segments), std::move(callback));
}

void BotClient::recallMessageById(int64_t messageId, Completion<void> callback) {
    impl_->history.recallMessageById(messageId, std::move(callback));
}

void BotClient::recallGroupMessage(uint64_t groupUin, uint64_t sequence, Completion<void> callback) {
    impl_->history.recallGroupMessage(groupUin, sequence, std::move(callback));
}

void BotClient::recallPrivateMessage(
    uint64_t userUin,
    uint64_t sequence,
    uint32_t random,
    uint32_t timestamp,
    uint64_t clientSequence,
    Completion<void> callback) {
    impl_->history.recallPrivateMessage(
        userUin, sequence, random, timestamp, clientSequence, std::move(callback));
}

void BotClient::setEssenceMessage(
    uint64_t groupUin,
    uint64_t sequence,
    uint32_t random,
    bool enable,
    Completion<void> callback) {
    impl_->history.setEssenceMessage(groupUin, sequence, random, enable, std::move(callback));
}

void BotClient::getGroupHistory(
    uint64_t groupUin,
    uint64_t startSequence,
    uint64_t endSequence,
    Completion<std::vector<protocol::BotMessage>> callback) {
    impl_->history.getGroupHistory(groupUin, startSequence, endSequence, std::move(callback));
}

void BotClient::getC2CHistory(
    uint64_t userUin,
    uint64_t startSequence,
    uint64_t endSequence,
    Completion<std::vector<protocol::BotMessage>> callback) {
    impl_->history.getC2CHistory(userUin, startSequence, endSequence, std::move(callback));
}

void BotClient::getRoamHistory(
    uint64_t userUin,
    uint32_t time,
    uint32_t count,
    Completion<std::vector<protocol::BotMessage>> callback) {
    impl_->history.getRoamHistory(userUin, time, count, std::move(callback));
}

void BotClient::fetchFriends(bool forceRefresh, Completion<std::vector<protocol::BotFriend>> callback) {
    impl_->directory->fetchFriends(forceRefresh, std::move(callback));
}

void BotClient::fetchGroups(bool forceRefresh, Completion<std::vector<protocol::BotGroup>> callback) {
    impl_->directory->fetchGroups(forceRefresh, std::move(callback));
}

void BotClient::fetchGroupMembers(
    uint64_t groupUin,
    bool forceRefresh,
    Completion<std::vector<protocol::BotGroupMember>> callback) {
    impl_->directory->fetchGroupMembers(groupUin, forceRefresh, std::move(callback));
}

void BotClient::fetchStranger(uint64_t userUin, Completion<protocol::BotStranger> callback) {
    impl_->directory->fetchStranger(userUin, std::move(callback));
}

void BotClient::loadSelfProfile(std::function<void(std::string nickname)> callback) {
    impl_->directory->loadSelfProfile(std::move(callback));
}

void BotClient::fetchGroupExtra(uint64_t groupUin, Completion<protocol::BotGroupExtra> callback) {
    impl_->groups.fetchGroupExtra(groupUin, std::move(callback));
}

void BotClient::fetchGroupNotifications(
    uint64_t count,
    bool filtered,
    Completion<std::vector<protocol::BotGroupNotification>> callback) {
    impl_->groups.fetchGroupNotifications(count, filtered, std::move(callback));
}

void BotClient::setGroupNotification(
    uint64_t sequence,
    uint64_t subType,
    uint64_t groupUin,
    protocol::GroupNotificationOperate operate,
    std::string message,
    Completion<void> callback) {
    impl_->groups.setGroupNotification(
        sequence, subType, groupUin, operate, std::move(message), std::move(callback));
}

void BotClient::muteGroupGlobal(uint64_t groupUin, bool isMute, Completion<void> callback) {
    impl_->groups.muteGroupGlobal(groupUin, isMute, std::move(callback));
}

void BotClient::muteGroupMember(
    uint64_t groupUin,
    uint64_t userUin,
    uint32_t durationSeconds,
    Completion<void> callback) {
    impl_->groups.muteGroupMember(groupUin, userUin, durationSeconds, std::move(callback));
}

void BotClient::kickGroupMember(
    uint64_t groupUin,
    uint64_t userUin,
    bool rejectAddRequest,
    std::string reason,
    Completion<void> callback) {
    impl_->groups.kickGroupMember(groupUin, userUin, rejectAddRequest, std::move(reason), std::move(callback));
}

void BotClient::renameGroup(uint64_t groupUin, std::string name, Completion<void> callback) {
    impl_->groups.renameGroup(groupUin, std::move(name), std::move(callback));
}

void BotClient::setGroupMemberCard(
    uint64_t groupUin,
    uint64_t userUin,
    std::string card,
    Completion<void> callback) {
    impl_->groups.setGroupMemberCard(groupUin, userUin, std::move(card), std::move(callback));
}

void BotClient::setGroupMemberSpecialTitle(
    uint64_t groupUin,
    uint64_t userUin,
    std::string title,
    Completion<void> callback) {
    impl_->groups.setGroupMemberSpecialTitle(groupUin, userUin, std::move(title), std::move(callback));
}

void BotClient::quitGroup(uint64_t groupUin, Completion<void> callback) {
    impl_->groups.quitGroup(groupUin, std::move(callback));
}

void BotClient::transferGroupOwner(uint64_t groupUin, uint64_t newOwnerUin, Completion<void> callback) {
    impl_->groups.transferGroupOwner(groupUin, newOwnerUin, std::move(callback));
}

void BotClient::setGroupRemark(uint64_t groupUin, std::string remark, Completion<void> callback) {
    impl_->groups.setGroupRemark(groupUin, std::move(remark), std::move(callback));
}

void BotClient::groupClockIn(uint64_t groupUin, Completion<protocol::BotGroupClockInResult> callback) {
    impl_->groups.groupClockIn(groupUin, std::move(callback));
}

void BotClient::setGroupAdmin(uint64_t groupUin, uint64_t userUin, bool isAdmin, Completion<void> callback) {
    impl_->groups.setGroupAdmin(groupUin, userUin, isAdmin, std::move(callback));
}

void BotClient::fetchFriendRequests(Completion<std::vector<protocol::BotFriendRequest>> callback) {
    impl_->social.fetchFriendRequests(std::move(callback));
}

void BotClient::setOnlineStatus(
    protocol::SetStatusRequest req,
    Completion<protocol::SetStatusResult> callback) {
    impl_->social.setOnlineStatus(std::move(req), std::move(callback));
}

void BotClient::fetchCookies(
    std::vector<std::string> domains,
    Completion<std::map<std::string, std::string>> callback) {
    impl_->social.fetchCookies(std::move(domains), std::move(callback));
}

void BotClient::fetchClientKey(Completion<protocol::ClientKeyResult> callback) {
    impl_->social.fetchClientKey(std::move(callback));
}

void BotClient::sendNudge(uint64_t peerUin, uint64_t targetUin, bool isGroup, Completion<void> callback) {
    impl_->social.sendNudge(peerUin, targetUin, isGroup, std::move(callback));
}

void BotClient::deleteFriend(uint64_t userUin, bool block, Completion<void> callback) {
    impl_->social.deleteFriend(userUin, block, std::move(callback));
}

void BotClient::setFriendRequest(std::string targetUid, bool accept, Completion<void> callback) {
    impl_->social.setFriendRequest(std::move(targetUid), accept, std::move(callback));
}

void BotClient::sendFriendLike(uint64_t userUin, uint32_t count, Completion<void> callback) {
    impl_->social.sendFriendLike(userUin, count, std::move(callback));
}

void BotClient::recallNudge(protocol::RecallNudgeRequest request, Completion<void> callback) {
    impl_->social.recallNudge(std::move(request), std::move(callback));
}

void BotClient::setGroupReaction(
    uint64_t groupUin,
    uint64_t sequence,
    std::string code,
    bool isAdd,
    Completion<void> callback) {
    impl_->social.setGroupReaction(groupUin, sequence, std::move(code), isAdd, std::move(callback));
}

void BotClient::setPinGroup(uint64_t groupUin, bool isPin, Completion<void> callback) {
    impl_->social.setPinGroup(groupUin, isPin, std::move(callback));
}

void BotClient::setPinFriend(uint64_t userUin, bool isPin, Completion<void> callback) {
    impl_->social.setPinFriend(userUin, isPin, std::move(callback));
}

void BotClient::fetchRKeys(Completion<std::vector<protocol::RKeyEntry>> callback) {
    impl_->media->fetchRKeys(std::move(callback));
}

void BotClient::rememberRKeys(std::vector<protocol::RKeyEntry> keys) {
    impl_->media->rememberRKeys(std::move(keys));
}

bool BotClient::hasFreshRKeys() const {
    return impl_->media->hasFreshRKeys();
}

std::string BotClient::imageDownloadUrl(std::string_view fileId, bool isGroup) const {
    return impl_->media->imageDownloadUrl(fileId, isGroup);
}

void BotClient::resolveImageDownloadUrl(
    bool isGroup,
    uint64_t peerUin,
    protocol::MessageSegment segment,
    std::function<void(std::string url)> callback) {
    impl_->media->resolveImageDownloadUrl(isGroup, peerUin, std::move(segment), std::move(callback));
}

void BotClient::ocrImage(std::string imageUrl, Completion<protocol::OcrResult> callback) {
    impl_->media->ocrImage(std::move(imageUrl), std::move(callback));
}

void BotClient::fetchHighwaySession(Completion<protocol::HighwaySessionResult> callback) {
    impl_->media->fetchHighwaySession(std::move(callback));
}

}  // namespace deepsuki::qqnt::runtime
