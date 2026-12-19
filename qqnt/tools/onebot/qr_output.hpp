#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "deepsuki/qqnt/util/qr_code.hpp"

namespace deepsuki::qqnt::cli::onebot {

void removeQrFileIfNeeded(const std::string& qrFile, bool keepQr);
void writeQrImageFile(const std::string& path,
                      const std::vector<std::uint8_t>& tlvPng,
                      const std::optional<util::QrCode>& fallbackQr);

} // namespace deepsuki::qqnt::cli::onebot
