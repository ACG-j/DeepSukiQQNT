module;
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

export module deepsuki.qqnt.runtime.group_actions;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.group_operations;
import deepsuki.qqnt.runtime.contact_directory;

export namespace deepsuki::qqnt::runtime::detail {

class GroupActions {
public:
    explicit GroupActions(std::shared_ptr<ContactDirectory> directory);

    void fetchGroupExtra(
        std::uint64_t groupUin,
        std::function<void(std::expected<protocol::BotGroupExtra, std::string>)> callback);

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

    void setGroupAdmin(
        std::uint64_t groupUin,
        std::uint64_t userUin,
        bool isAdmin,
        std::function<void(std::expected<void, std::string>)> callback);

private:
    // Contact state and session are shared; pending lookups hold only weak references.
    std::shared_ptr<ContactDirectory> directory_;
};

}  // namespace deepsuki::qqnt::runtime::detail
