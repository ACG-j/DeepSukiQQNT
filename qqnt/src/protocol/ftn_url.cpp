module deepsuki.qqnt.protocol.ftn_url;
import std;

namespace deepsuki::qqnt::protocol::ftn_url {
namespace {

constexpr std::string_view kHexUpper = "0123456789ABCDEF";

}  // namespace

std::string bytesToHexUpper(std::span<const std::uint8_t> bytes) {
    std::string out(bytes.size() * 2, '0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        out[i * 2] = kHexUpper[bytes[i] >> 4];
        out[i * 2 + 1] = kHexUpper[bytes[i] & 0x0f];
    }
    return out;
}

std::string encodeQueryValue(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    for (unsigned char ch : value) {
        const bool unreserved =
            (ch >= 'A' && ch <= 'Z') ||
            (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') ||
            ch == '-' || ch == '_' || ch == '.' || ch == '~';
        if (unreserved) {
            out.push_back(static_cast<char>(ch));
        } else {
            out.push_back('%');
            out.push_back(kHexUpper[ch >> 4]);
            out.push_back(kHexUpper[ch & 0x0f]);
        }
    }
    return out;
}

std::string formatFtnDownloadUrl(
    std::string_view host,
    std::span<const std::uint8_t> urlBytes,
    std::string_view fileName) {
    return "https://" + std::string(host) + "/ftn_handler/" +
           bytesToHexUpper(urlBytes) + "/?fname=" + encodeQueryValue(fileName);
}

}  // namespace deepsuki::qqnt::protocol::ftn_url
