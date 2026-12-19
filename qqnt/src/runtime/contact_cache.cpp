module deepsuki.qqnt.runtime.contact_cache;
import std;
import deepsuki.qqnt.protocol.contact_types;

namespace deepsuki::qqnt::runtime {

void ContactCache::learnIdentity(std::uint64_t uin, std::string_view uid) {
    if (uin == 0 || uid.empty()) {
        return;
    }
    std::lock_guard lock(mutex_);
    std::string uidStr(uid);
    uinByUid_[uidStr] = uin;
    uidByUin_[uin] = std::move(uidStr);
}

void ContactCache::setFriends(
    std::vector<protocol::BotFriend> friends,
    std::vector<protocol::BotFriendCategory> categories) {
    std::lock_guard lock(mutex_);
    for (const auto& f : friends) {
        if (f.uin != 0 && !f.uid.empty()) {
            uinByUid_[f.uid] = f.uin;
            uidByUin_[f.uin] = f.uid;
        }
    }
    friends_ = std::move(friends);
    categories_ = std::move(categories);
    friendsLoaded_ = true;
}

void ContactCache::setGroups(std::vector<protocol::BotGroup> groups) {
    std::lock_guard lock(mutex_);
    groups_ = std::move(groups);
    groupsLoaded_ = true;
}

void ContactCache::setGroupMembers(std::uint64_t groupUin, std::vector<protocol::BotGroupMember> members) {
    std::lock_guard lock(mutex_);
    for (const auto& m : members) {
        if (m.uin != 0 && !m.uid.empty()) {
            uinByUid_[m.uid] = m.uin;
            uidByUin_[m.uin] = m.uid;
        }
    }
    groupMembers_[groupUin] = std::move(members);
}

void ContactCache::setStranger(const protocol::BotStranger& stranger) {
    if (stranger.uin == 0) {
        return;
    }
    std::lock_guard lock(mutex_);
    if (!stranger.uid.empty()) {
        uinByUid_[stranger.uid] = stranger.uin;
        uidByUin_[stranger.uin] = stranger.uid;
    }
    strangers_[stranger.uin] = stranger;
}

void ContactCache::clear() {
    std::lock_guard lock(mutex_);
    friendsLoaded_ = false;
    groupsLoaded_ = false;
    friends_.clear();
    categories_.clear();
    groups_.clear();
    groupMembers_.clear();
    strangers_.clear();
    uinByUid_.clear();
    uidByUin_.clear();
}

bool ContactCache::hasFriends() const {
    std::lock_guard lock(mutex_);
    return friendsLoaded_;
}

bool ContactCache::hasGroups() const {
    std::lock_guard lock(mutex_);
    return groupsLoaded_;
}

bool ContactCache::hasGroupMembers(std::uint64_t groupUin) const {
    std::lock_guard lock(mutex_);
    return groupMembers_.contains(groupUin);
}

std::uint64_t ContactCache::resolveUin(std::string_view uid) const {
    if (uid.empty()) {
        return 0;
    }
    std::lock_guard lock(mutex_);
    if (auto it = uinByUid_.find(std::string(uid)); it != uinByUid_.end()) {
        return it->second;
    }
    return 0;
}

std::string ContactCache::resolveUid(std::uint64_t uin) const {
    if (uin == 0) {
        return {};
    }
    std::lock_guard lock(mutex_);
    if (auto it = uidByUin_.find(uin); it != uidByUin_.end()) {
        return it->second;
    }
    return {};
}

std::vector<protocol::BotFriend> ContactCache::friends() const {
    std::lock_guard lock(mutex_);
    return friends_;
}

std::vector<protocol::BotFriendCategory> ContactCache::friendCategories() const {
    std::lock_guard lock(mutex_);
    return categories_;
}

std::vector<protocol::BotGroup> ContactCache::groups() const {
    std::lock_guard lock(mutex_);
    return groups_;
}

std::vector<protocol::BotGroupMember> ContactCache::groupMembers(std::uint64_t groupUin) const {
    std::lock_guard lock(mutex_);
    if (auto it = groupMembers_.find(groupUin); it != groupMembers_.end()) {
        return it->second;
    }
    return {};
}

std::optional<protocol::BotFriend> ContactCache::findFriend(std::uint64_t uin) const {
    std::lock_guard lock(mutex_);
    for (const auto& f : friends_) {
        if (f.uin == uin) {
            return f;
        }
    }
    return std::nullopt;
}

std::optional<protocol::BotGroup> ContactCache::findGroup(std::uint64_t groupUin) const {
    std::lock_guard lock(mutex_);
    for (const auto& g : groups_) {
        if (g.groupUin == groupUin) {
            return g;
        }
    }
    return std::nullopt;
}

std::optional<protocol::BotGroupMember> ContactCache::findGroupMember(
    std::uint64_t groupUin,
    std::uint64_t userUin) const {
    std::lock_guard lock(mutex_);
    auto it = groupMembers_.find(groupUin);
    if (it == groupMembers_.end()) {
        return std::nullopt;
    }
    for (const auto& m : it->second) {
        if (m.uin == userUin) {
            return m;
        }
    }
    return std::nullopt;
}

std::optional<protocol::BotStranger> ContactCache::findStranger(std::uint64_t userUin) const {
    std::lock_guard lock(mutex_);
    if (auto it = strangers_.find(userUin); it != strangers_.end()) {
        return it->second;
    }
    return std::nullopt;
}

}  // namespace deepsuki::qqnt::runtime
