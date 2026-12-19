#pragma once

#include "deepsuki/qqnt/protocol/contact_services.hpp"
#include "deepsuki/qqnt/runtime/contact_cache.hpp"
#include "deepsuki/qqnt/session/bot_session.hpp"

#include <stop_token>

namespace deepsuki::qqnt::runtime::detail {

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
        uint64_t groupUin,
        bool forceRefresh,
        std::function<void(std::expected<std::vector<protocol::BotGroupMember>, std::string>)> callback);

    void fetchStranger(
        uint64_t userUin,
        std::function<void(std::expected<protocol::BotStranger, std::string>)> callback);
    void loadSelfProfile(std::function<void(std::string nickname)> callback);

private:
    struct FriendPages;
    struct MemberPages;
    void fetchFriendPage(FriendPages pages, std::vector<uint8_t> cookie);
    void fetchMemberPage(MemberPages pages, std::vector<uint8_t> cookie);

    const std::stop_token stop_;
};

}  // namespace deepsuki::qqnt::runtime::detail
