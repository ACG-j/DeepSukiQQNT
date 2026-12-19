#pragma once

#include "deepsuki/qqnt/protocol/contact_services.hpp"
#include "deepsuki/qqnt/protocol/social_ops.hpp"
#include "deepsuki/qqnt/protocol/system_services.hpp"

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace deepsuki::qqnt::runtime::detail {

class ContactDirectory;

class SocialActions {
public:
    explicit SocialActions(std::shared_ptr<ContactDirectory> directory);

    void fetchFriendRequests(
        std::function<void(std::expected<std::vector<protocol::BotFriendRequest>, std::string>)> callback);

    void setOnlineStatus(
        protocol::SetStatusRequest req,
        std::function<void(std::expected<protocol::SetStatusResult, std::string>)> callback);

    void fetchCookies(
        std::vector<std::string> domains,
        std::function<void(std::expected<std::map<std::string, std::string>, std::string>)> callback);

    void fetchClientKey(
        std::function<void(std::expected<protocol::ClientKeyResult, std::string>)> callback);

    void sendNudge(
        uint64_t peerUin,
        uint64_t targetUin,
        bool isGroup,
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

private:
    // Contact state and session are shared; pending lookups hold only weak references.
    std::shared_ptr<ContactDirectory> directory_;
};

}  // namespace deepsuki::qqnt::runtime::detail
