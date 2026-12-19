module;
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.protocol.contact_services;
export import deepsuki.qqnt.protocol.contact_types;

export namespace deepsuki::qqnt::protocol {

struct FetchFriendsPage {
    std::uint32_t seq{0};
    std::vector<std::uint8_t> nextCookie;
    bool isEnd{true};
    std::vector<BotFriend> friends;
    std::vector<BotFriendCategory> categories;
};

struct FetchGroupMembersPage {
    std::uint64_t groupUin{0};
    std::uint32_t memberCount{0};
    std::vector<BotGroupMember> members;
    std::vector<std::uint8_t> nextCookie;
};

// FetchFriends (OidbSvcTrpcTcp.0xfd4_1)
[[nodiscard]] std::vector<std::uint8_t> buildFetchFriendsOidb(
    std::uint32_t localSeq = 13,
    std::int64_t time = 0,
    std::span<const std::uint8_t> cookie = {});
[[nodiscard]] std::expected<FetchFriendsPage, std::string> parseFetchFriendsOidb(
    std::span<const std::uint8_t> oidbPayload);

// FetchGroups (OidbSvcTrpcTcp.0xfe5_2)
[[nodiscard]] std::vector<std::uint8_t> buildFetchGroupsOidb();
[[nodiscard]] std::expected<std::vector<BotGroup>, std::string> parseFetchGroupsOidb(
    std::span<const std::uint8_t> oidbPayload);

// FetchGroupMembers (OidbSvcTrpcTcp.0xfe7_3)
[[nodiscard]] std::vector<std::uint8_t> buildFetchGroupMembersOidb(
    std::uint64_t groupUin,
    std::span<const std::uint8_t> cookie = {});
[[nodiscard]] std::expected<FetchGroupMembersPage, std::string> parseFetchGroupMembersOidb(
    std::span<const std::uint8_t> oidbPayload);

// FetchStranger (OidbSvcTrpcTcp.0xfe1_2)
[[nodiscard]] std::vector<std::uint8_t> buildFetchStrangerByUinOidb(std::uint64_t uin);
[[nodiscard]] std::vector<std::uint8_t> buildFetchStrangerByUidOidb(std::string_view uid);
[[nodiscard]] std::expected<BotStranger, std::string> parseFetchStrangerOidb(
    std::span<const std::uint8_t> oidbPayload);

// FetchGroupExtra (OidbSvcTrpcTcp.0x88d_0)
[[nodiscard]] std::vector<std::uint8_t> buildFetchGroupExtraOidb(std::uint64_t groupUin, std::uint64_t random = 0);
[[nodiscard]] std::expected<BotGroupExtra, std::string> parseFetchGroupExtraOidb(
    std::span<const std::uint8_t> oidbPayload);

// FetchFriendRequests (OidbSvcTrpcTcp.0x5cf_11)
[[nodiscard]] std::vector<std::uint8_t> buildFetchFriendRequestsOidb(
    std::string_view selfUid,
    std::uint32_t requestCount = 80);
[[nodiscard]] std::expected<std::vector<BotFriendRequest>, std::string> parseFetchFriendRequestsOidb(
    std::span<const std::uint8_t> oidbPayload);

// FetchGroupNotifications (OidbSvcTrpcTcp.0x10c0_1 / 0x10c0_2)
[[nodiscard]] std::vector<std::uint8_t> buildFetchGroupNotificationsOidb(
    std::uint64_t count = 20,
    std::uint64_t startSequence = 0,
    bool filtered = false);
[[nodiscard]] std::expected<std::vector<BotGroupNotification>, std::string> parseFetchGroupNotificationsOidb(
    std::span<const std::uint8_t> oidbPayload,
    bool filtered = false);

// SetGroupNotification (OidbSvcTrpcTcp.0x10c8_1)
[[nodiscard]] std::vector<std::uint8_t> buildSetGroupNotificationOidb(
    std::uint64_t sequence,
    std::uint64_t subType,
    std::uint64_t groupUin,
    GroupNotificationOperate operate,
    std::string_view message = {});
[[nodiscard]] std::expected<void, std::string> parseSetGroupNotificationOidb(
    std::span<const std::uint8_t> oidbPayload);

}  // namespace deepsuki::qqnt::protocol
