#pragma once

#include "deepsuki/qqnt/codec/service_frame.hpp"
#include "deepsuki/qqnt/codec/sso.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace deepsuki::qqnt::cli::probe {

struct ParsedReply {
    codec::ServiceFrame service;
    codec::SsoResponse sso;
    std::string keyName;
};

std::string toHex(std::span<const std::uint8_t> data);
std::optional<ParsedReply> decodeReply(
    std::span<const std::uint8_t> frame,
    const std::vector<std::pair<std::string, std::array<std::uint8_t, 16>>>& keys);

} // namespace deepsuki::qqnt::cli::probe
