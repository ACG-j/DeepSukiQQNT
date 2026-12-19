module;
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.protocol.group_operations;

export namespace deepsuki::qqnt::protocol {

struct BotGroupClockInResult {
    bool isSuccess{false};
    std::string title;
    std::string keepDayText;
    std::string groupRankText;
    std::int64_t clockInTime{0};
    std::string detailUrl;
};

// OidbSvcTrpcTcp.0x89a_0
[[nodiscard]] std::vector<std::uint8_t> buildGroupMuteGlobalOidb(std::uint64_t groupUin, bool isMute);
[[nodiscard]] std::expected<void, std::string> parseGroupMuteGlobalOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0x1253_1
[[nodiscard]] std::vector<std::uint8_t> buildGroupMuteMemberOidb(
    std::uint64_t groupUin,
    std::string_view targetUid,
    std::uint32_t durationSeconds);
[[nodiscard]] std::expected<void, std::string> parseGroupMuteMemberOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0x8a0_1
[[nodiscard]] std::vector<std::uint8_t> buildGroupKickMemberOidb(
    std::uint64_t groupUin,
    std::string_view targetUid,
    bool rejectAddRequest,
    std::string_view reason = {});
[[nodiscard]] std::expected<void, std::string> parseGroupKickMemberOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0x89a_15
[[nodiscard]] std::vector<std::uint8_t> buildGroupRenameOidb(
    std::uint64_t groupUin,
    std::string_view groupName);
[[nodiscard]] std::expected<void, std::string> parseGroupRenameOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0x8fc_3
[[nodiscard]] std::vector<std::uint8_t> buildGroupMemberCardOidb(
    std::uint64_t groupUin,
    std::string_view targetUid,
    std::string_view card);
[[nodiscard]] std::expected<void, std::string> parseGroupMemberCardOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0x8fc_2
[[nodiscard]] std::vector<std::uint8_t> buildGroupSpecialTitleOidb(
    std::uint64_t groupUin,
    std::string_view targetUid,
    std::string_view title);
[[nodiscard]] std::expected<void, std::string> parseGroupSpecialTitleOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0x1097_1
[[nodiscard]] std::vector<std::uint8_t> buildGroupQuitOidb(std::uint64_t groupUin);
[[nodiscard]] std::expected<void, std::string> parseGroupQuitOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0x89e_0
[[nodiscard]] std::vector<std::uint8_t> buildGroupTransferOidb(
    std::uint64_t groupUin,
    std::uint64_t oldOwnerUin,
    std::uint64_t newOwnerUin);
[[nodiscard]] std::expected<void, std::string> parseGroupTransferOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0xf16_1
[[nodiscard]] std::vector<std::uint8_t> buildGroupRemarkOidb(
    std::uint64_t groupUin,
    std::string_view remark);
[[nodiscard]] std::expected<void, std::string> parseGroupRemarkOidb(
    std::span<const std::uint8_t> oidbPayload);

// OidbSvcTrpcTcp.0xeb7_1
[[nodiscard]] std::vector<std::uint8_t> buildGroupClockInOidb(
    std::uint64_t botUin,
    std::uint64_t groupUin,
    std::string_view clientVersion);
[[nodiscard]] std::expected<BotGroupClockInResult, std::string> parseGroupClockInOidb(
    std::span<const std::uint8_t> oidbPayload);

}  // namespace deepsuki::qqnt::protocol
