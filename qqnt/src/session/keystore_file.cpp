#include "deepsuki/qqnt/session/keystore_file.hpp"

#include "deepsuki/qqnt/net/http_ws_util.hpp"

#include <openssl/crypto.h>
#include <openssl/evp.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#include <sddl.h>
#include <openssl/rand.h>
#else
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace deepsuki::qqnt::session {
namespace {

// Stage the complete file next to its destination. Never unlink the old
// state on failure, and never follow or truncate a pre-existing .tmp file.
std::expected<void, std::string> replaceState(
    const std::filesystem::path& dest, std::string_view bytes) {
    std::error_code ec;
    if (dest.has_parent_path()) {
        std::filesystem::create_directories(dest.parent_path(), ec);
        if (ec) return std::unexpected("could not create state directory");
    }
#ifdef _WIN32
    std::array<unsigned char, 16> random{};
    if (RAND_bytes(random.data(), static_cast<int>(random.size())) != 1)
        return std::unexpected("could not create temporary state file");
    std::wstring name = L".state-";
    for (const auto byte : random) {
        constexpr wchar_t digits[] = L"0123456789abcdef";
        name += digits[byte >> 4];
        name += digits[byte & 15];
    }
    const auto temp = dest.parent_path() / (name + L".tmp");
    // Restrict the file at creation, before the first byte is written.
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;FA;;;OW)(A;;FA;;;SY)", SDDL_REVISION_1, &descriptor, nullptr))
        return std::unexpected("could not protect temporary state file");
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE};
    const HANDLE handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, &attributes,
                                      CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    LocalFree(descriptor);
    if (handle == INVALID_HANDLE_VALUE)
        return std::unexpected("could not create temporary state file");
    while (!bytes.empty()) {
        DWORD count = 0;
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(bytes.size(), 65536));
        if (!WriteFile(handle, bytes.data(), chunk, &count, nullptr) || count == 0) break;
        bytes.remove_prefix(count);
    }
    const bool flushed = bytes.empty() && FlushFileBuffers(handle);
    const bool closed = CloseHandle(handle) != FALSE;
    if (!flushed || !closed ||
        !MoveFileExW(temp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        return std::unexpected("could not commit state file");
    }
#else
    const auto directory = dest.has_parent_path() ? dest.parent_path() : std::filesystem::path(".");
    auto temp = (directory / ".state-XXXXXX").string();
    const int fd = ::mkstemp(temp.data());  // exclusive, owner read/write only
    if (fd < 0) return std::unexpected("could not create temporary state file");
    while (!bytes.empty()) {
        const auto count = ::write(fd, bytes.data(), std::min<std::size_t>(bytes.size(), 65536));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        bytes.remove_prefix(static_cast<std::size_t>(count));
    }
    const bool flushed = bytes.empty() && ::fsync(fd) == 0;
    const bool closed = ::close(fd) == 0;
    if (!flushed || !closed || ::rename(temp.c_str(), dest.c_str()) != 0) {
        ::unlink(temp.c_str());
        return std::unexpected("could not commit state file");
    }
    // The replacement is committed. Some filesystems cannot sync directories;
    // try for crash durability without reporting the already committed save as failed.
    const int dir = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dir >= 0) {
        (void)::fsync(dir);
        (void)::close(dir);
    }
#endif
    return {};
}

void wipe(std::vector<std::uint8_t>& bytes) noexcept {
    if (!bytes.empty()) {
        OPENSSL_cleanse(bytes.data(), bytes.size());
        bytes.clear();
    }
}

void wipeKey(std::array<std::uint8_t, 16>& key) noexcept {
    OPENSSL_cleanse(key.data(), key.size());
}

std::vector<std::uint8_t> decodeBase64(std::string_view text) {
    std::string filtered;
    filtered.reserve(text.size());
    for (const char c : text) {
        if (c != '\n' && c != '\r' && c != ' ' && c != '\t') {
            filtered.push_back(c);
        }
    }
    if (filtered.empty() || (filtered.size() % 4) != 0) {
        return {};
    }
    std::vector<std::uint8_t> out(filtered.size() / 4 * 3);
    const int written = EVP_DecodeBlock(
        out.data(),
        reinterpret_cast<const unsigned char*>(filtered.data()),
        static_cast<int>(filtered.size()));
    if (written < 0) {
        return {};
    }
    std::size_t pad = 0;
    if (!filtered.empty() && filtered.back() == '=') {
        ++pad;
    }
    if (filtered.size() > 1 && filtered[filtered.size() - 2] == '=') {
        ++pad;
    }
    if (static_cast<std::size_t>(written) < pad) {
        return {};
    }
    out.resize(static_cast<std::size_t>(written) - pad);
    return out;
}

std::expected<std::vector<std::uint8_t>, std::string> readBytes(const nlohmann::json& obj, const char* key) {
    if (!obj.contains(key) || !obj.at(key).is_string()) {
        return std::unexpected(std::string("keystore missing ") + key);
    }
    auto bytes = decodeBase64(obj.at(key).get<std::string>());
    if (bytes.empty()) {
        return std::unexpected(std::string("keystore field ") + key + " is empty or not base64");
    }
    return bytes;
}

std::array<std::uint8_t, 16> guidFromJson(const nlohmann::json& value) {
    std::array<std::uint8_t, 16> guid{};
    if (!value.is_string()) {
        return guid;
    }
    const auto text = value.get<std::string>();
    if (text.size() == 32 || text.size() == 36) {
        std::string hex;
        for (const char c : text) {
            if (c != '-') {
                hex.push_back(c);
            }
        }
        if (hex.size() == 32) {
            auto nibble = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            bool ok = true;
            for (std::size_t i = 0; i < 16; ++i) {
                const int hi = nibble(hex[i * 2]);
                const int lo = nibble(hex[i * 2 + 1]);
                if (hi < 0 || lo < 0) {
                    ok = false;
                    break;
                }
                guid[i] = static_cast<std::uint8_t>((hi << 4) | lo);
            }
            if (ok) {
                return guid;
            }
        }
    }
    auto bytes = decodeBase64(text);
    if (bytes.size() == 16) {
        std::copy(bytes.begin(), bytes.end(), guid.begin());
    }
    OPENSSL_cleanse(bytes.data(), bytes.size());
    return guid;
}

} // namespace

KeystoreSnapshot::~KeystoreSnapshot() {
    wipe(a2);
    wipe(d2);
    wipeKey(d2Key);
}

KeystoreSnapshot::KeystoreSnapshot(const KeystoreSnapshot& other)
    : uin(other.uin),
      uid(other.uid),
      deviceName(other.deviceName),
      guid(other.guid),
      a2(other.a2),
      d2(other.d2),
      d2Key(other.d2Key) {}

KeystoreSnapshot& KeystoreSnapshot::operator=(const KeystoreSnapshot& other) {
    if (this != &other) {
        wipe(a2);
        wipe(d2);
        wipeKey(d2Key);
        uin = other.uin;
        uid = other.uid;
        deviceName = other.deviceName;
        guid = other.guid;
        a2 = other.a2;
        d2 = other.d2;
        d2Key = other.d2Key;
    }
    return *this;
}

KeystoreSnapshot::KeystoreSnapshot(KeystoreSnapshot&& other) noexcept
    : uin(other.uin),
      uid(std::move(other.uid)),
      deviceName(std::move(other.deviceName)),
      guid(other.guid),
      a2(std::move(other.a2)),
      d2(std::move(other.d2)),
      d2Key(other.d2Key) {
    other.uin = 0;
    wipeKey(other.guid);
    wipeKey(other.d2Key);
}

KeystoreSnapshot& KeystoreSnapshot::operator=(KeystoreSnapshot&& other) noexcept {
    if (this != &other) {
        wipe(a2);
        wipe(d2);
        wipeKey(d2Key);
        uin = other.uin;
        uid = std::move(other.uid);
        deviceName = std::move(other.deviceName);
        guid = other.guid;
        a2 = std::move(other.a2);
        d2 = std::move(other.d2);
        d2Key = other.d2Key;
        other.uin = 0;
        wipeKey(other.guid);
        wipeKey(other.d2Key);
    }
    return *this;
}

bool KeystoreSnapshot::canFastLogin() const noexcept {
    return uin != 0 && !uid.empty() && !a2.empty() && !d2.empty();
}

std::expected<KeystoreSnapshot, std::string> loadKeystoreFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::unexpected("could not open keystore");
    }
    const auto json = nlohmann::json::parse(in, nullptr, false);
    if (json.is_discarded() || !json.is_object()) {
        return std::unexpected("keystore is not a JSON object");
    }
    KeystoreSnapshot snap;
    if (json.contains("Uin") && json["Uin"].is_number_unsigned()) {
        snap.uin = json["Uin"].get<std::uint64_t>();
    } else if (json.contains("uin") && json["uin"].is_number_unsigned()) {
        snap.uin = json["uin"].get<std::uint64_t>();
    }
    if (json.contains("Uid") && json["Uid"].is_string()) {
        snap.uid = json["Uid"].get<std::string>();
    } else if (json.contains("uid") && json["uid"].is_string()) {
        snap.uid = json["uid"].get<std::string>();
    }
    if (json.contains("DeviceName") && json["DeviceName"].is_string()) {
        snap.deviceName = json["DeviceName"].get<std::string>();
    }
    if (json.contains("Guid")) {
        snap.guid = guidFromJson(json["Guid"]);
    }
    const nlohmann::json* sigs = nullptr;
    if (json.contains("WLoginSigs") && json["WLoginSigs"].is_object()) {
        sigs = &json["WLoginSigs"];
    } else if (json.contains("session") && json["session"].is_object()) {
        sigs = &json["session"];
    }
    if (sigs == nullptr) {
        return std::unexpected("keystore has no WLoginSigs object");
    }
    auto a2 = readBytes(*sigs, sigs->contains("A2") ? "A2" : "a2");
    auto d2 = readBytes(*sigs, sigs->contains("D2") ? "D2" : "d2");
    auto d2Key = readBytes(*sigs, sigs->contains("D2Key") ? "D2Key" : "d2_key");
    if (!a2.has_value() || !d2.has_value() || !d2Key.has_value()) {
        return std::unexpected(!a2 ? a2.error() : (!d2 ? d2.error() : d2Key.error()));
    }
    if (d2Key->size() != 16) {
        return std::unexpected("keystore D2Key must be 16 bytes");
    }
    snap.a2 = std::move(*a2);
    snap.d2 = std::move(*d2);
    std::copy(d2Key->begin(), d2Key->end(), snap.d2Key.begin());
    wipe(*d2Key);
    if (!snap.canFastLogin()) {
        return std::unexpected("keystore is missing uin, uid, or tickets");
    }
    return snap;
}

std::expected<void, std::string> saveKeystoreFile(const std::string& path, const KeystoreSnapshot& snapshot) {
    if (!snapshot.canFastLogin()) {
        return std::unexpected("refusing to write a keystore without tickets");
    }
    nlohmann::json json = {
        {"Uin", snapshot.uin},
        {"Uid", snapshot.uid},
        {"DeviceName", snapshot.deviceName},
        {"Guid", net::base64Encode(snapshot.guid)},
        {"WLoginSigs",
         {{"A2", net::base64Encode(snapshot.a2)},
          {"D2", net::base64Encode(snapshot.d2)},
          {"D2Key", net::base64Encode(snapshot.d2Key)}}},
    };
    return replaceState(std::filesystem::path(path), json.dump(2) + '\n');
}

} // namespace deepsuki::qqnt::session
