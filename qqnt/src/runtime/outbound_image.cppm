module;
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.runtime.outbound_image;
import deepsuki.qqnt.protocol.rich_media;

export namespace deepsuki::qqnt::runtime::detail {

std::string fileNameOf(std::string_view ref);

std::expected<protocol::RichMediaFile, std::string> describeOutboundImage(
    std::vector<std::uint8_t> bytes, std::string_view ref);

} // namespace deepsuki::qqnt::runtime::detail
