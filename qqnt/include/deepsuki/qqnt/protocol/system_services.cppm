module;
#include <cstdint>
#include <expected>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.protocol.system_services;
import deepsuki.qqnt.device_identity;
import deepsuki.qqnt.platform.profile;

export namespace deepsuki::qqnt::protocol {

struct SsoInfoSyncResult {
    bool registered{false};
    std::string message;
};

struct KickNtNotice {
    std::int64_t uin{0};
    bool isSameDevice{false};
    std::string tipsInfo;
    std::string tipsTitle;
};

struct SetStatusRequest {
    std::int32_t status{10};
    std::int32_t extStatus{0};
    std::int32_t batteryStatus{0};
    bool hasCustomExt{false};
    std::uint64_t customFaceId{0};
    std::string customWording;
    std::uint64_t customFaceType{0};
};

struct SetStatusResult {
    std::int32_t errCode{0};
    std::string errMsg;
};

struct ClientKeyResult {
    std::string key;
    std::uint32_t expiration{0};
};

std::vector<std::uint8_t> buildInputStatusOidb(std::string_view uid, std::uint32_t eventType);

// trpc.msg.register_proxy.RegisterProxy.SsoInfoSync
std::vector<std::uint8_t> buildSsoInfoSyncRequest(
    const platform::ClientProfile& profile,
    const DeviceIdentity& device,
    std::uint32_t reqRandom = 0,
    bool userTriggered = false);
std::expected<SsoInfoSyncResult, std::string> parseSsoInfoSyncResponse(
    std::span<const std::uint8_t> payload);

// trpc.qq_new_tech.status_svc.StatusService.SsoHeartBeat
std::vector<std::uint8_t> buildSsoHeartBeatRequest();
std::expected<std::uint64_t, std::string> parseSsoHeartBeatResponse(
    std::span<const std::uint8_t> payload);

// trpc.qq_new_tech.status_svc.StatusService.UnRegister
std::vector<std::uint8_t> buildSsoUnregisterRequest();
std::expected<std::string, std::string> parseSsoUnregisterResponse(
    std::span<const std::uint8_t> payload);

// trpc.qq_new_tech.status_svc.StatusService.KickNT
std::expected<KickNtNotice, std::string> parseKickNtNotice(
    std::span<const std::uint8_t> payload);

// trpc.qq_new_tech.status_svc.StatusService.SetStatus
std::vector<std::uint8_t> buildSetStatusRequest(const SetStatusRequest& req);
std::expected<SetStatusResult, std::string> parseSetStatusResponse(
    std::span<const std::uint8_t> payload);

// OidbSvcTrpcTcp.0x102a_0 & 0x102a_1
std::vector<std::uint8_t> buildFetchCookiesOidb(const std::vector<std::string>& domains);
std::expected<std::map<std::string, std::string>, std::string> parseFetchCookiesOidb(
    std::span<const std::uint8_t> payload);
std::vector<std::uint8_t> buildFetchClientKeyOidb();
std::expected<ClientKeyResult, std::string> parseFetchClientKeyOidb(
    std::span<const std::uint8_t> payload);

} // namespace deepsuki::qqnt::protocol
