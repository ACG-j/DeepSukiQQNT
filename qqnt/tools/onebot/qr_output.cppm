export module deepsuki.qqnt.cli.onebot:qr_output;

import std;
import deepsuki.qqnt.util.qr_code;

export namespace deepsuki::qqnt::cli::onebot {

void removeQrFileIfNeeded(const std::string& qrFile, bool keepQr);
void writeQrImageFile(const std::string& path,
                      const std::vector<std::uint8_t>& tlvPng,
                      const std::optional<util::QrCode>& fallbackQr);

} // namespace deepsuki::qqnt::cli::onebot
