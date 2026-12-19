module;
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

export module deepsuki.qqnt.sign.qsign_protocol;
import deepsuki.qqnt.sign.qsign_types;
import deepsuki.qqnt.sign.qsign_http;

export namespace deepsuki::qqnt::sign::detail {

std::optional<std::string> deriveChannelUrl(const std::string& signUrl, std::string_view suffix);
std::string signBody(const std::string& cmd, std::int32_t seq, std::span<const std::uint8_t> src,
                     const std::string& uin, const std::string& machineId, const std::string& qimei);
std::string sessionBody(const std::string& uin, const std::string& machineId,
                        const std::string& qimei, std::chrono::milliseconds wait);
std::string completeBody(const std::string& machineId, std::uint64_t requestId, bool ok,
                         const std::string& cmdOrError, std::span<const std::uint8_t> responsePayload);
std::string pollBody(const std::string& machineId, std::chrono::milliseconds wait);
std::string closeBody(const std::string& machineId);
HttpJsonCallback adaptSignResponse(QSignCallback callback);
HttpJsonCallback adaptChannelResponse(SecurityChannelCallback callback);

} // namespace deepsuki::qqnt::sign::detail
