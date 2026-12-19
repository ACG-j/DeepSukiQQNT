module;
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.contact_directory;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.session.bot_session;

export namespace deepsuki::qqnt::runtime::detail {

// One directory per client. All UID consumers share this cache. Each in-flight
// page owns its partial result and only weakly references the directory.
class ContactDirectory : public std::enable_shared_from_this<ContactDirectory> {
public:
    ContactDirectory(std::shared_ptr<session::BotSession> session, std::stop_token stop);

    const std::shared_ptr<session::BotSession> session;
    ContactCache contacts;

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
    void loadSelfProfile(std::function<void(std::string nickname)> callback);

private:
    struct FriendPages;
    struct MemberPages;
    void fetchFriendPage(FriendPages pages, std::vector<std::uint8_t> cookie);
    void fetchMemberPage(MemberPages pages, std::vector<std::uint8_t> cookie);

    const std::stop_token stop_;
};

}  // namespace deepsuki::qqnt::runtime::detail
