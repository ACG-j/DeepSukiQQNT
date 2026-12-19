#include "qr_output.hpp"
#include "deepsuki/qqnt/logging/console_logger.hpp"

#include <filesystem>
#include <fstream>

namespace deepsuki::qqnt::cli::onebot {

void removeQrFileIfNeeded(const std::string& qrFile, bool keepQr) {
    if (keepQr || qrFile.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::remove(qrFile, ec);
}

void writeQrImageFile(
    const std::string& path,
    const std::vector<std::uint8_t>& tlvPng,
    const std::optional<util::QrCode>& fallbackQr) {
    if (path.empty()) {
        return;
    }
    std::vector<std::uint8_t> bytes = tlvPng;
    if (bytes.empty() && fallbackQr.has_value()) {
        auto generated = fallbackQr->encodePng(8, 4);
        if (generated.has_value()) {
            bytes = std::move(*generated);
        }
    }
    if (bytes.empty()) {
        logging::console().warn("qr", "no PNG payload returned and fallback PNG generation failed.");
        return;
    }

    std::error_code ec;
    const auto fsPath = std::filesystem::path(path);
    if (fsPath.has_parent_path()) {
        std::filesystem::create_directories(fsPath.parent_path(), ec);
    }
    std::ofstream out(fsPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        logging::console().error("qr", "failed to write QR image file: " + path);
        return;
    }
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    out.flush();
    const auto absPath = std::filesystem::weakly_canonical(fsPath, ec);
    logging::console().info("qr", "QR image saved to: " + (ec ? fsPath.string() : absPath.string()));
}

} // namespace deepsuki::qqnt::cli::onebot
