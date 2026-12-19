module;
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.protocol.oidb;

export namespace deepsuki::qqnt::protocol {

struct OidbEnvelope {
    std::uint32_t command{0};
    std::uint32_t service{0};
    std::uint32_t result{0};
    std::vector<std::uint8_t> body;
    std::string message;
    std::uint32_t reserved{0};
};

// OIDB framing: Oidb { 1: command, 2: service, 3: result, 4: body, 5: message, 12: reserved }
std::vector<std::uint8_t> encodeOidb(std::uint32_t command, std::uint32_t service,
                                     std::span<const std::uint8_t> body,
                                     std::uint32_t reserved = 0);
std::expected<OidbEnvelope, std::string> decodeOidb(std::span<const std::uint8_t> payload);

// Services with conventional result codes use these checks; other replies use decodeOidb.
std::expected<OidbEnvelope, std::string> checkSimpleOidb(
    std::span<const std::uint8_t> oidbPayload, std::string_view cmdLabel);
std::expected<void, std::string> checkVoidOidb(
    std::span<const std::uint8_t> oidbPayload, std::string_view cmdLabel);

}  // namespace deepsuki::qqnt::protocol
