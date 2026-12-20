module;
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.social_actions;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.runtime.contact_directory;

export namespace deepsuki::qqnt::runtime::detail {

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
        std::uint64_t peerUin,
        std::uint64_t targetUin,
        bool isGroup,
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

    void setSelfLongNick(
        std::string longNick,
        std::function<void(std::expected<void, std::string>)> callback);

    void fetchUnidirectionalFriendList(
        std::function<void(std::expected<std::string, std::string>)> callback);

    void setProfile(
        protocol::ProfileUpdate update,
        std::function<void(std::expected<void, std::string>)> callback);

private:
    // Contact state and session are shared; pending lookups hold only weak references.
    std::shared_ptr<ContactDirectory> directory_;
};

}  // namespace deepsuki::qqnt::runtime::detail
