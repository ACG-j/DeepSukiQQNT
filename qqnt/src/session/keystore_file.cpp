module;

module deepsuki.qqnt.session.keystore_file;
import std;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.session.keystore_replace;
import deepsuki.qqnt.session.session_secret;

import mcpplibs.mwrap.openssl;
import nlohmann.json;

using namespace mcpplibs::mwrap::openssl::macros;

namespace deepsuki::qqnt::session {
namespace {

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
    detail::cleanseBytes(a2);
    detail::cleanseBytes(d2);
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
        detail::cleanseBytes(a2);
        detail::cleanseBytes(d2);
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
        detail::cleanseBytes(a2);
        detail::cleanseBytes(d2);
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
    detail::cleanseBytes(*d2Key);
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
    return detail::replaceState(std::filesystem::path(path), json.dump(2) + '\n');
}

} // namespace deepsuki::qqnt::session
