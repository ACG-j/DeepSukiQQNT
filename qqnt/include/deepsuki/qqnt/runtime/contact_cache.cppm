module;
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

export module deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.protocol.contact_types;

export namespace deepsuki::qqnt::runtime {

class ContactCache {
public:
    void learnIdentity(std::uint64_t uin, std::string_view uid);
    void setFriends(std::vector<protocol::BotFriend> friends, std::vector<protocol::BotFriendCategory> categories);
    void setGroups(std::vector<protocol::BotGroup> groups);
    void setGroupMembers(std::uint64_t groupUin, std::vector<protocol::BotGroupMember> members);
    void setStranger(const protocol::BotStranger& stranger);
    void clear();

    [[nodiscard]] bool hasFriends() const;
    [[nodiscard]] bool hasGroups() const;
    [[nodiscard]] bool hasGroupMembers(std::uint64_t groupUin) const;

    [[nodiscard]] std::uint64_t resolveUin(std::string_view uid) const;
    [[nodiscard]] std::string resolveUid(std::uint64_t uin) const;

    [[nodiscard]] std::vector<protocol::BotFriend> friends() const;
    [[nodiscard]] std::vector<protocol::BotFriendCategory> friendCategories() const;
    [[nodiscard]] std::vector<protocol::BotGroup> groups() const;
    [[nodiscard]] std::vector<protocol::BotGroupMember> groupMembers(std::uint64_t groupUin) const;

    [[nodiscard]] std::optional<protocol::BotFriend> findFriend(std::uint64_t uin) const;
    [[nodiscard]] std::optional<protocol::BotGroup> findGroup(std::uint64_t groupUin) const;
    [[nodiscard]] std::optional<protocol::BotGroupMember> findGroupMember(std::uint64_t groupUin, std::uint64_t userUin) const;
    [[nodiscard]] std::optional<protocol::BotStranger> findStranger(std::uint64_t userUin) const;

private:
    mutable std::mutex mutex_;
    bool friendsLoaded_{false};
    bool groupsLoaded_{false};
    std::vector<protocol::BotFriend> friends_;
    std::vector<protocol::BotFriendCategory> categories_;
    std::vector<protocol::BotGroup> groups_;
    std::unordered_map<std::uint64_t, std::vector<protocol::BotGroupMember>> groupMembers_;
    std::unordered_map<std::uint64_t, protocol::BotStranger> strangers_;
    std::unordered_map<std::string, std::uint64_t> uinByUid_;
    std::unordered_map<std::uint64_t, std::string> uidByUin_;
};

}  // namespace deepsuki::qqnt::runtime
