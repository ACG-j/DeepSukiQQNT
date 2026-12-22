module;
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

export module deepsuki.qqnt.protocol.ftn_url;

export namespace deepsuki::qqnt::protocol::ftn_url {

[[nodiscard]] std::string bytesToHexUpper(std::span<const std::uint8_t> bytes);

[[nodiscard]] std::string encodeQueryValue(std::string_view value);

[[nodiscard]] std::string formatFtnDownloadUrl(
    std::string_view host,
    std::span<const std::uint8_t> urlBytes,
    std::string_view fileName);

}  // namespace deepsuki::qqnt::protocol::ftn_url
