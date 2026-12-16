#pragma once

#include "deepsuki/qqnt/protocol/rich_media.hpp"

#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace deepsuki::qqnt::runtime::detail {

inline std::string fileNameOf(std::string_view ref) {
    const auto slash = ref.find_last_of("/\\");
    std::string name = slash == std::string_view::npos ? std::string(ref) : std::string(ref.substr(slash + 1));
    const auto q = name.find('?');
    if (q != std::string::npos) {
        name.erase(q);
    }
    return name.empty() ? "file.bin" : name;
}

inline std::expected<protocol::RichMediaFile, std::string> describeOutboundImage(
    std::vector<std::uint8_t> bytes, std::string_view ref) {
    const auto probed = protocol::probeImage(bytes);
    if (!probed) {
        return std::unexpected(probed.error());
    }
    // Inline resources have no basename; let the detected format choose it.
    return protocol::describeImage(std::move(bytes),
        ref.starts_with("base64://") ? std::string{} : fileNameOf(ref));
}

} // namespace deepsuki::qqnt::runtime::detail
