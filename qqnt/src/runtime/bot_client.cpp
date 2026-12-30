module;
// MinGW needs the header here to emit make_shared's tag as COMDAT.
#include <memory>

module deepsuki.qqnt.runtime.bot_client;
import std;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.group_operations;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.runtime.bot_client_callbacks;
import deepsuki.qqnt.runtime.client_events;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.runtime.group_actions;
import deepsuki.qqnt.runtime.media_access;
import deepsuki.qqnt.runtime.message_history;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.runtime.message_sender;
import deepsuki.qqnt.runtime.social_actions;
import deepsuki.qqnt.session.bot_session;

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
    std::shared_ptr<detail::MediaAccess> media;
    std::shared_ptr<detail::MessageSender> sender;
    std::shared_ptr<detail::ClientEvents> events;
    detail::MessageHistory history;
    detail::GroupActions groups;
    detail::SocialActions social;

    Impl(std::shared_ptr<session::BotSession> session, std::size_t maxMessageHistory)
        : directory(std::make_shared<detail::ContactDirectory>(session, stop.get_token())),
          store(std::make_shared<MessageIdStore>(maxMessageHistory)),
          media(std::make_shared<detail::MediaAccess>(std::move(session))),
          sender(std::make_shared<detail::MessageSender>(directory, store, stop.get_token(), media)),
          events(std::make_shared<detail::ClientEvents>(directory, store, sender, media, stop.get_token())),
          history(directory, store), groups(directory), social(directory) {}
};

BotClient::BotClient(
    std::shared_ptr<session::BotSession> session,
    std::size_t maxMessageHistory)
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

std::uint64_t BotClient::addListener(BotClientCallbacks callbacks) {
    return impl_->events->addListener(std::move(callbacks));
}

void BotClient::removeListener(std::uint64_t listenerId) {
    impl_->events->removeListener(listenerId);
}

void BotClient::setSukiCommandEnabled(bool enabled) {
    impl_->events->setSukiCommandEnabled(enabled);
}

bool BotClient::sukiCommandEnabled() const noexcept {
    return impl_->events->sukiCommandEnabled();
}

void BotClient::setFlashSaveDir(std::string dir) { impl_->events->setFlashSaveDir(std::move(dir)); }
std::string BotClient::flashSaveDir() const { return impl_->events->flashSaveDir(); }

void BotClient::sendGroupMessage(
    std::uint64_t groupUin,
    std::vector<protocol::MessageSegment> segments,
    Completion<SentMessageInfo> callback) {
    impl_->sender->sendGroupMessage(groupUin, std::move(segments), std::move(callback));
}

void BotClient::sendPrivateMessage(
    std::uint64_t userUin,
    std::vector<protocol::MessageSegment> segments,
    Completion<SentMessageInfo> callback) {
    impl_->sender->sendPrivateMessage(userUin, std::move(segments), std::move(callback));
}

void BotClient::recallMessageById(std::int64_t messageId, Completion<void> callback) {
    impl_->history.recallMessageById(messageId, std::move(callback));
}

void BotClient::recallGroupMessage(std::uint64_t groupUin, std::uint64_t sequence, Completion<void> callback) {
    impl_->history.recallGroupMessage(groupUin, sequence, std::move(callback));
}

void BotClient::recallPrivateMessage(
    std::uint64_t userUin,
    std::uint64_t sequence,
    std::uint32_t random,
    std::uint32_t timestamp,
    std::uint64_t clientSequence,
    Completion<void> callback) {
    impl_->history.recallPrivateMessage(
        userUin, sequence, random, timestamp, clientSequence, std::move(callback));
}

void BotClient::setEssenceMessage(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::uint32_t random,
    bool enable,
    Completion<void> callback) {
    impl_->history.setEssenceMessage(groupUin, sequence, random, enable, std::move(callback));
}

void BotClient::markMessageReadById(std::int64_t messageId, Completion<void> callback) {
    impl_->history.markMessageReadById(messageId, std::move(callback));
}

void BotClient::markGroupMessagesRead(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    Completion<void> callback) {
    impl_->history.markGroupMessagesRead(groupUin, sequence, std::move(callback));
}

void BotClient::markPrivateMessagesRead(
    std::uint64_t userUin,
    std::uint64_t sequence,
    std::uint64_t timestamp,
    Completion<void> callback) {
    impl_->history.markPrivateMessagesRead(userUin, sequence, timestamp, std::move(callback));
}

void BotClient::getGroupHistory(
    std::uint64_t groupUin,
    std::uint64_t startSequence,
    std::uint64_t endSequence,
    Completion<std::vector<protocol::BotMessage>> callback) {
    impl_->history.getGroupHistory(groupUin, startSequence, endSequence, std::move(callback));
}

void BotClient::getC2CHistory(
    std::uint64_t userUin,
    std::uint64_t startSequence,
    std::uint64_t endSequence,
    Completion<std::vector<protocol::BotMessage>> callback) {
    impl_->history.getC2CHistory(userUin, startSequence, endSequence, std::move(callback));
}

void BotClient::getRoamHistory(
    std::uint64_t userUin,
    std::uint32_t time,
    std::uint32_t count,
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
    std::uint64_t groupUin,
    bool forceRefresh,
    Completion<std::vector<protocol::BotGroupMember>> callback) {
    impl_->directory->fetchGroupMembers(groupUin, forceRefresh, std::move(callback));
}

void BotClient::fetchStranger(std::uint64_t userUin, Completion<protocol::BotStranger> callback) {
    impl_->directory->fetchStranger(userUin, std::move(callback));
}

void BotClient::loadSelfProfile(std::function<void(std::string nickname)> callback) {
    impl_->directory->loadSelfProfile(std::move(callback));
}

void BotClient::fetchGroupExtra(std::uint64_t groupUin, Completion<protocol::BotGroupExtra> callback) {
    impl_->groups.fetchGroupExtra(groupUin, std::move(callback));
}

void BotClient::fetchGroupNotifications(
    std::uint64_t count,
    bool filtered,
    Completion<std::vector<protocol::BotGroupNotification>> callback) {
    impl_->groups.fetchGroupNotifications(count, filtered, std::move(callback));
}

void BotClient::setGroupNotification(
    std::uint64_t sequence,
    std::uint64_t subType,
    std::uint64_t groupUin,
    protocol::GroupNotificationOperate operate,
    std::string message,
    Completion<void> callback) {
    impl_->groups.setGroupNotification(
        sequence, subType, groupUin, operate, std::move(message), std::move(callback));
}

void BotClient::muteGroupGlobal(std::uint64_t groupUin, bool isMute, Completion<void> callback) {
    impl_->groups.muteGroupGlobal(groupUin, isMute, std::move(callback));
}

void BotClient::muteGroupMember(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    std::uint32_t durationSeconds,
    Completion<void> callback) {
    impl_->groups.muteGroupMember(groupUin, userUin, durationSeconds, std::move(callback));
}

void BotClient::kickGroupMember(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    bool rejectAddRequest,
    std::string reason,
    Completion<void> callback) {
    impl_->groups.kickGroupMember(groupUin, userUin, rejectAddRequest, std::move(reason), std::move(callback));
}

void BotClient::renameGroup(std::uint64_t groupUin, std::string name, Completion<void> callback) {
    impl_->groups.renameGroup(groupUin, std::move(name), std::move(callback));
}

void BotClient::setGroupMemberCard(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    std::string card,
    Completion<void> callback) {
    impl_->groups.setGroupMemberCard(groupUin, userUin, std::move(card), std::move(callback));
}

void BotClient::setGroupMemberSpecialTitle(
    std::uint64_t groupUin,
    std::uint64_t userUin,
    std::string title,
    Completion<void> callback) {
    impl_->groups.setGroupMemberSpecialTitle(groupUin, userUin, std::move(title), std::move(callback));
}

void BotClient::quitGroup(std::uint64_t groupUin, Completion<void> callback) {
    impl_->groups.quitGroup(groupUin, std::move(callback));
}

void BotClient::transferGroupOwner(std::uint64_t groupUin, std::uint64_t newOwnerUin, Completion<void> callback) {
    impl_->groups.transferGroupOwner(groupUin, newOwnerUin, std::move(callback));
}

void BotClient::setGroupRemark(std::uint64_t groupUin, std::string remark, Completion<void> callback) {
    impl_->groups.setGroupRemark(groupUin, std::move(remark), std::move(callback));
}

void BotClient::groupClockIn(std::uint64_t groupUin, Completion<protocol::BotGroupClockInResult> callback) {
    impl_->groups.groupClockIn(groupUin, std::move(callback));
}

void BotClient::setGroupAdmin(std::uint64_t groupUin, std::uint64_t userUin, bool isAdmin, Completion<void> callback) {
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

void BotClient::sendNudge(std::uint64_t peerUin, std::uint64_t targetUin, bool isGroup, Completion<void> callback) {
    impl_->social.sendNudge(peerUin, targetUin, isGroup, std::move(callback));
}

void BotClient::deleteFriend(std::uint64_t userUin, bool block, Completion<void> callback) {
    impl_->social.deleteFriend(userUin, block, std::move(callback));
}

void BotClient::setFriendRequest(std::string targetUid, bool accept, Completion<void> callback) {
    impl_->social.setFriendRequest(std::move(targetUid), accept, std::move(callback));
}

void BotClient::sendFriendLike(std::uint64_t userUin, std::uint32_t count, Completion<void> callback) {
    impl_->social.sendFriendLike(userUin, count, std::move(callback));
}

void BotClient::recallNudge(protocol::RecallNudgeRequest request, Completion<void> callback) {
    impl_->social.recallNudge(std::move(request), std::move(callback));
}

void BotClient::setGroupReaction(
    std::uint64_t groupUin,
    std::uint64_t sequence,
    std::string code,
    bool isAdd,
    Completion<void> callback) {
    impl_->social.setGroupReaction(groupUin, sequence, std::move(code), isAdd, std::move(callback));
}

void BotClient::setPinGroup(std::uint64_t groupUin, bool isPin, Completion<void> callback) {
    impl_->social.setPinGroup(groupUin, isPin, std::move(callback));
}

void BotClient::setPinFriend(std::uint64_t userUin, bool isPin, Completion<void> callback) {
    impl_->social.setPinFriend(userUin, isPin, std::move(callback));
}

void BotClient::setSelfLongNick(std::string longNick, Completion<void> callback) {
    impl_->social.setSelfLongNick(std::move(longNick), std::move(callback));
}

void BotClient::fetchUnidirectionalFriendList(Completion<std::string> callback) {
    impl_->social.fetchUnidirectionalFriendList(std::move(callback));
}

void BotClient::setProfile(protocol::ProfileUpdate update, Completion<void> callback) {
    impl_->social.setProfile(std::move(update), std::move(callback));
}

void BotClient::requestPttTrans(
    const protocol::PttTransRequest& req,
    Completion<protocol::PttTransResult> callback) {
    impl_->media->requestPttTrans(req, std::move(callback));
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
    std::uint64_t peerUin,
    protocol::MessageSegment segment,
    std::function<void(std::string url)> callback) {
    impl_->media->resolveImageDownloadUrl(isGroup, peerUin, std::move(segment), std::move(callback));
}

void BotClient::resolveRecordDownloadUrl(
    bool isGroup,
    std::uint64_t peerUin,
    protocol::MessageSegment segment,
    std::function<void(std::string url)> callback) {
    impl_->media->resolveRecordDownloadUrl(isGroup, peerUin, std::move(segment), std::move(callback));
}

void BotClient::resolveVideoDownloadUrl(
    bool isGroup,
    std::uint64_t peerUin,
    protocol::MessageSegment segment,
    std::function<void(std::string url)> callback) {
    impl_->media->resolveVideoDownloadUrl(isGroup, peerUin, std::move(segment), std::move(callback));
}

void BotClient::resolveFileDownloadUrl(
    std::string fileId,
    std::string fileHash,
    std::string fileName,
    std::function<void(std::string url)> callback) {
    impl_->media->resolveFileDownloadUrl(
        std::move(fileId), std::move(fileHash), std::move(fileName), std::move(callback));
}

void BotClient::downloadMediaUrl(
    std::string url,
    Completion<std::vector<std::uint8_t>> callback) {
    impl_->media->downloadMediaUrl(std::move(url), std::move(callback));
}

void BotClient::ocrImage(std::string imageUrl, Completion<protocol::OcrResult> callback) {
    impl_->media->ocrImage(std::move(imageUrl), std::move(callback));
}

void BotClient::fetchHighwaySession(Completion<protocol::HighwaySessionResult> callback) {
    impl_->media->fetchHighwaySession(std::move(callback));
}

}  // namespace deepsuki::qqnt::runtime
