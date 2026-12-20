module;
// Keep standard headers limited to interface declarations; importing std here
// leaks the std BMI through bot_client.cppm into milky/server.cpp and triggers
// unordered_set noexcept merge conflicts on Windows ARM64 GCC 17.
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.protocol.account_ext;

export namespace deepsuki::qqnt::protocol {

// MQUpdateSvc_com_qq_ti.web.OidbSvc.0xe17_0 — unidirectional friend block list.
// Both request and response carry a JSON string in OIDB body field 3.
inline constexpr std::string_view kCmdUnidirectionalFriendList =
    "MQUpdateSvc_com_qq_ti.web.OidbSvc.0xe17_0";

[[nodiscard]] std::vector<std::uint8_t> buildUnidirectionalFriendListOidb(
    std::uint64_t selfUin,
    std::uint32_t limit = 99);
[[nodiscard]] std::expected<std::string, std::string> parseUnidirectionalFriendListOidb(
    std::span<const std::uint8_t> oidbPayload);

// pttTrans.TransGroupPttReq / pttTrans.TransC2CPttReq — voice-to-text trigger & response.
struct PttTransRequest {
    bool isGroup{false};
    std::uint64_t msgId{0};
    std::uint64_t senderUin{0};
    std::uint64_t peerUin{0};
    std::string uuid;
    std::string md5Hex;
    std::uint32_t duration{0};
    std::uint32_t fileSize{0};
    std::uint32_t format{0};
    std::uint32_t fileId{0};
};

struct PttTransResult {
    std::uint32_t errCode{0};
    std::string text;
};

struct PttTransPushData {
    std::uint64_t msgId{0};
    std::string text;
};

[[nodiscard]] std::string pttTransCommand(bool isGroup);
[[nodiscard]] std::vector<std::uint8_t> buildPttTransReq(const PttTransRequest& req);
[[nodiscard]] std::expected<PttTransResult, std::string> parsePttTransResp(
    bool isGroup,
    std::span<const std::uint8_t> payload);
[[nodiscard]] PttTransPushData parsePttTransPush(std::span<const std::uint8_t> payload);

// Highway cmdId=3000 extend blob for group avatar upload.
inline constexpr std::uint32_t kHighwayCmdUserAvatar = 90;
inline constexpr std::uint32_t kHighwayCmdGroupAvatar = 3000;
[[nodiscard]] std::vector<std::uint8_t> buildGroupAvatarExtra(std::uint64_t groupUin);

// OidbSvcTrpcTcp.0x112a_2 — set self profile fields (20002=nickname, 102=personalNote, 20009=sex).
struct ProfileUpdate {
    std::optional<std::string> nickname;
    std::optional<std::string> personalNote;
    std::optional<std::uint32_t> sex;
};
[[nodiscard]] std::vector<std::uint8_t> buildSetProfileOidb(
    std::uint64_t uin,
    const ProfileUpdate& update);

}  // namespace deepsuki::qqnt::protocol
