module;
#include <expected>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>

export module deepsuki.qqnt.management.config;

export namespace deepsuki::qqnt::management {

// Only OneBot endpoint configuration is editable. All other config is preserved.
std::expected<nlohmann::json, std::string> readConfig(const std::string& path);
std::pair<std::string, bool> redactSignUrlForDisplay(std::string url);
std::expected<nlohmann::json, std::string> updateEndpoints(
    const std::string& path, const nlohmann::json& request, bool save);
std::expected<nlohmann::json, std::string> readSukiSetting(const std::string& path);
std::expected<nlohmann::json, std::string> saveSukiSetting(const std::string& path, const nlohmann::json& request);

} // namespace deepsuki::qqnt::management
