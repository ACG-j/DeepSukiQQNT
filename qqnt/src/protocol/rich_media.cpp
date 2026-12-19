#include "deepsuki/qqnt/protocol/rich_media.hpp"

#include "deepsuki/qqnt/crypto/hash.hpp"

#include <algorithm>
#include <utility>

namespace deepsuki::qqnt::protocol {
namespace {

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t off) {
    return (static_cast<std::uint32_t>(b[off]) << 24) | (static_cast<std::uint32_t>(b[off + 1]) << 16) |
           (static_cast<std::uint32_t>(b[off + 2]) << 8) | static_cast<std::uint32_t>(b[off + 3]);
}

std::uint32_t le16(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint32_t>(b[off]) | (static_cast<std::uint32_t>(b[off + 1]) << 8);
}

bool startsWith(std::span<const std::uint8_t> data, std::string_view text) {
    if (data.size() < text.size()) {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (data[i] != static_cast<std::uint8_t>(text[i])) {
            return false;
        }
    }
    return true;
}

std::uint32_t silkSeconds(std::span<const std::uint8_t> payload) {
    std::size_t pos = 0;
    if (!payload.empty() && payload[0] == 0x02) {
        ++pos;
    }
    constexpr std::string_view kHeader = "#!SILK_V3";
    if (!startsWith(payload.subspan(pos), kHeader)) {
        return 0;
    }
    pos += kHeader.size();
    if (pos < payload.size() && payload[pos] == '\n') {
        ++pos;
    }
    std::uint32_t frames = 0;
    while (pos + 2 <= payload.size() && frames < 100000) {
        const std::uint32_t len = (static_cast<std::uint32_t>(payload[pos]) << 8) | payload[pos + 1];
        pos += 2;
        if (len == 0 || pos + len > payload.size()) {
            break;
        }
        pos += len;
        ++frames;
    }
    if (frames == 0) {
        return 1;
    }
    return std::max<std::uint32_t>(1, (frames * 20U + 999U) / 1000U);
}

void fillHashes(RichMediaFile& file) {
    const auto md5 = crypto::md5(file.bytes);
    const auto sha = crypto::sha1(file.bytes);
    file.md5Hex = upperHex(md5);
    file.sha1Hex = upperHex(sha);
}

} // namespace

std::string upperHex(std::span<const std::uint8_t> bytes) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out(bytes.size() * 2, '0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        out[i * 2] = kHex[bytes[i] >> 4];
        out[i * 2 + 1] = kHex[bytes[i] & 0x0f];
    }
    return out;
}

std::expected<std::vector<std::uint8_t>, std::string> parseHex(std::string_view hex) {
    if ((hex.size() % 2) != 0) {
        return std::unexpected(std::string("hex length must be even"));
    }
    std::vector<std::uint8_t> out;
    out.reserve(hex.size() / 2);
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const int hi = nibble(hex[i]);
        const int lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) {
            return std::unexpected(std::string("hex contains a non-hex digit"));
        }
        out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
    }
    return out;
}

std::expected<ImageProbe, std::string> probeImage(std::span<const std::uint8_t> bytes) {
    ImageProbe probe;
    if (bytes.size() >= 24 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G') {
        probe.format = 1001;
        probe.extension = "png";
        probe.width = be32(bytes, 16);
        probe.height = be32(bytes, 20);
        return probe;
    }
    if (bytes.size() >= 6 && bytes[0] == 'G' && bytes[1] == 'I' && bytes[2] == 'F') {
        probe.format = 2000;
        probe.extension = "gif";
        probe.width = le16(bytes, 6);
        probe.height = le16(bytes, 8);
        return probe;
    }
    if (bytes.size() >= 26 && bytes[0] == 'B' && bytes[1] == 'M') {
        probe.format = 1005;
        probe.extension = "bmp";
        probe.width = le16(bytes, 18);
        probe.height = le16(bytes, 22);
        return probe;
    }
    if (bytes.size() >= 4 && bytes[0] == 0xff && bytes[1] == 0xd8) {
        probe.format = 1000;
        probe.extension = "jpg";
        std::size_t pos = 2;
        while (pos + 8 < bytes.size()) {
            if (bytes[pos] != 0xff) {
                break;
            }
            while (pos < bytes.size() && bytes[pos] == 0xff) {
                ++pos;
            }
            if (pos >= bytes.size()) {
                break;
            }
            const std::uint8_t marker = bytes[pos++];
            if (marker == 0xd9 || marker == 0xda) {
                break;
            }
            if (pos + 1 >= bytes.size()) {
                break;
            }
            const std::uint32_t segLen = (static_cast<std::uint32_t>(bytes[pos]) << 8) | bytes[pos + 1];
            if (segLen < 2 || pos + segLen > bytes.size()) {
                break;
            }
            if ((marker >= 0xc0 && marker <= 0xc3) || (marker >= 0xc5 && marker <= 0xc7) ||
                (marker >= 0xc9 && marker <= 0xcb) || (marker >= 0xcd && marker <= 0xcf)) {
                probe.height = (static_cast<std::uint32_t>(bytes[pos + 3]) << 8) | bytes[pos + 4];
                probe.width = (static_cast<std::uint32_t>(bytes[pos + 5]) << 8) | bytes[pos + 6];
                return probe;
            }
            pos += segLen;
        }
        return probe;
    }
    return std::unexpected(std::string("unsupported image container; expected png, jpeg, gif, or bmp"));
}

std::expected<AudioProbe, std::string> probeAudio(std::span<const std::uint8_t> bytes) {
    AudioProbe probe;
    std::span<const std::uint8_t> body = bytes;
    if (!bytes.empty() && bytes[0] == 0x02) {
        body = bytes.subspan(1);
    }
    if (startsWith(body, "#!SILK_V3")) {
        probe.silk = true;
        probe.extension = "silk";
        probe.durationSeconds = silkSeconds(bytes);
        return probe;
    }
    if (startsWith(bytes, "#!AMR")) {
        probe.amr = true;
        probe.extension = "amr";
        probe.durationSeconds = 1;
        return probe;
    }
    return std::unexpected(
        std::string("record must already be SILK or AMR; external transcoding is required and was not performed"));
}

RichMediaFile describeImage(std::vector<std::uint8_t> bytes, std::string fileName) {
    RichMediaFile file;
    file.bytes = std::move(bytes);
    file.typeCode = 1;
    if (auto probed = probeImage(file.bytes); probed.has_value()) {
        file.picFormat = probed->format == 0 ? 1000 : probed->format;
        file.width = probed->width;
        file.height = probed->height;
        if (fileName.empty()) {
            file.fileName = "image." + probed->extension;
        }
    } else {
        file.picFormat = 1000;
        if (fileName.empty()) {
            file.fileName = "image.jpg";
        }
    }
    if (!fileName.empty()) {
        file.fileName = std::move(fileName);
    }
    fillHashes(file);
    if (file.fileName.find('.') == std::string::npos) {
        file.fileName += ".jpg";
    }
    return file;
}

std::expected<RichMediaFile, std::string> describeRecord(std::vector<std::uint8_t> bytes, std::string fileName) {
    auto probed = probeAudio(bytes);
    if (!probed.has_value()) {
        return std::unexpected(probed.error());
    }
    RichMediaFile file;
    file.bytes = std::move(bytes);
    file.typeCode = 3;
    file.durationSeconds = probed->durationSeconds;
    file.fileName = fileName.empty() ? ("voice." + probed->extension) : std::move(fileName);
    fillHashes(file);
    return file;
}

RichMediaFile describeVideo(std::vector<std::uint8_t> bytes, std::string fileName, std::uint32_t durationSeconds) {
    RichMediaFile file;
    file.bytes = std::move(bytes);
    file.typeCode = 2;
    file.durationSeconds = durationSeconds;
    file.fileName = fileName.empty() ? "video.mp4" : std::move(fileName);
    fillHashes(file);
    return file;
}

} // namespace deepsuki::qqnt::protocol
