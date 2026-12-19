#pragma once

#include "deepsuki/qqnt/protocol/contact_services.hpp"
#include "deepsuki/qqnt/protocol/group_operations.hpp"

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace deepsuki::qqnt::runtime::detail {

class ContactDirectory;

class GroupActions {
public:
    explicit GroupActions(std::shared_ptr<ContactDirectory> directory);

    void fetchGroupExtra(
        uint64_t groupUin,
        std::function<void(std::expected<protocol::BotGroupExtra, std::string>)> callback);

    void fetchGroupNotifications(
        uint64_t count,
        bool filtered,
        std::function<void(std::expected<std::vector<protocol::BotGroupNotification>, std::string>)> callback);

    void setGroupNotification(
        uint64_t sequence,
        uint64_t subType,
        uint64_t groupUin,
        protocol::GroupNotificationOperate operate,
        std::string message,
        std::function<void(std::expected<void, std::string>)> callback);

    void muteGroupGlobal(
        uint64_t groupUin,
        bool isMute,
        std::function<void(std::expected<void, std::string>)> callback);

    void muteGroupMember(
        uint64_t groupUin,
        uint64_t userUin,
        uint32_t durationSeconds,
        std::function<void(std::expected<void, std::string>)> callback);

    void kickGroupMember(
        uint64_t groupUin,
        uint64_t userUin,
        bool rejectAddRequest,
        std::string reason,
        std::function<void(std::expected<void, std::string>)> callback);

    void renameGroup(
        uint64_t groupUin,
        std::string name,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupMemberCard(
        uint64_t groupUin,
        uint64_t userUin,
        std::string card,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupMemberSpecialTitle(
        uint64_t groupUin,
        uint64_t userUin,
        std::string title,
        std::function<void(std::expected<void, std::string>)> callback);

    void quitGroup(
        uint64_t groupUin,
        std::function<void(std::expected<void, std::string>)> callback);

    void transferGroupOwner(
        uint64_t groupUin,
        uint64_t newOwnerUin,
        std::function<void(std::expected<void, std::string>)> callback);

    void setGroupRemark(
        uint64_t groupUin,
        std::string remark,
        std::function<void(std::expected<void, std::string>)> callback);

    void groupClockIn(
        uint64_t groupUin,
        std::function<void(std::expected<protocol::BotGroupClockInResult, std::string>)> callback);

    void setGroupAdmin(
        uint64_t groupUin,
        uint64_t userUin,
        bool isAdmin,
        std::function<void(std::expected<void, std::string>)> callback);

private:
    // Contact state and session are shared; pending lookups hold only weak references.
    std::shared_ptr<ContactDirectory> directory_;
};

}  // namespace deepsuki::qqnt::runtime::detail
