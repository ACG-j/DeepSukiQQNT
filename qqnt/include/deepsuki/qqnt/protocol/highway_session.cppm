module;
#include <cstdint>
#include <expected>
#include <map>
#include <span>
#include <string>
#include <vector>

export module deepsuki.qqnt.protocol.highway_session;

export namespace deepsuki::qqnt::protocol {

struct HighwaySessionResult {
    std::vector<std::uint8_t> sigSession;
    std::vector<std::uint8_t> sessionKey;
    std::map<std::uint32_t, std::vector<std::string>> serversByServiceType;
};

// HttpConn.0x6ff_501
[[nodiscard]] std::vector<std::uint8_t> buildHighwaySessionReq(std::span<const std::uint8_t> a2Ticket);
[[nodiscard]] std::expected<HighwaySessionResult, std::string> parseHighwaySessionResp(
    std::span<const std::uint8_t> payload,
    std::uint64_t botUin);

}  // namespace deepsuki::qqnt::protocol
