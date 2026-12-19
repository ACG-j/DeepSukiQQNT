#pragma once

#include "deepsuki/qqnt/util/qr_code.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace deepsuki::qqnt::cli::onebot {

void removeQrFileIfNeeded(const std::string& qrFile, bool keepQr);
void writeQrImageFile(const std::string& path,
                      const std::vector<std::uint8_t>& tlvPng,
                      const std::optional<util::QrCode>& fallbackQr);

} // namespace deepsuki::qqnt::cli::onebot
