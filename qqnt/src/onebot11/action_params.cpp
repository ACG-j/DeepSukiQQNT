#include "action_params.hpp"

#include "deepsuki/qqnt/json.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <system_error>

namespace deepsuki::qqnt::onebot11 {
namespace {

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

} // namespace

uint64_t getJsonU64(const nlohmann::json& obj, const char* key, uint64_t fallback) {
    if (!obj.is_object() || !obj.contains(key)) {
        return fallback;
    }
    const auto& v = obj.at(key);
    if (v.is_number_unsigned()) {
        return v.get<uint64_t>();
    }
    if (v.is_number_integer()) {
        const auto val = v.get<int64_t>();
        return val >= 0 ? static_cast<uint64_t>(val) : fallback;
    }
    if (v.is_string()) {
        const auto s = v.get<std::string>();
        uint64_t parsed = 0;
        auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), parsed);
        if (ec == std::errc{} && ptr == s.data() + s.size()) {
            return parsed;
        }
    }
    return fallback;
}

int64_t getJsonI64(const nlohmann::json& obj, const char* key, int64_t fallback) {
    if (!obj.is_object() || !obj.contains(key)) {
        return fallback;
    }
    const auto& v = obj.at(key);
    if (v.is_number_integer()) {
        return v.get<int64_t>();
    }
    if (v.is_number_unsigned()) {
        return static_cast<int64_t>(v.get<uint64_t>());
    }
    if (v.is_string()) {
        const auto s = v.get<std::string>();
        int64_t parsed = 0;
        auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), parsed);
        if (ec == std::errc{} && ptr == s.data() + s.size()) {
            return parsed;
        }
    }
    return fallback;
}

bool getJsonBool(const nlohmann::json& obj, const char* key, bool fallback) {
    if (!obj.is_object() || !obj.contains(key)) {
        return fallback;
    }
    const auto& v = obj.at(key);
    if (v.is_boolean()) {
        return v.get<bool>();
    }
    if (v.is_number_integer()) {
        return v.get<int64_t>() != 0;
    }
    if (v.is_string()) {
        const auto s = toLowerAscii(v.get<std::string>());
        if (s == "true" || s == "1" || s == "yes") return true;
        if (s == "false" || s == "0" || s == "no") return false;
    }
    return fallback;
}

std::string getJsonString(const nlohmann::json& obj, const char* key, std::string_view fallback) {
    if (!obj.is_object() || !obj.contains(key)) {
        return std::string(fallback);
    }
    const auto& v = obj.at(key);
    if (v.is_string()) {
        return v.get<std::string>();
    }
    if (v.is_number_integer()) {
        return std::to_string(v.get<int64_t>());
    }
    if (v.is_number_unsigned()) {
        return std::to_string(v.get<uint64_t>());
    }
    return std::string(fallback);
}

} // namespace deepsuki::qqnt::onebot11
