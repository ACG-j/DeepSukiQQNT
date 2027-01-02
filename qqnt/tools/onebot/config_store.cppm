export module deepsuki.qqnt.cli.onebot:config_store;

import std;
import nlohmann.json;

export namespace deepsuki::qqnt::cli::onebot {

using Json = nlohmann::json;

std::string resolveConfigPath(const std::optional<std::string>& configOpt,
                              std::string_view positionalPath = {});
std::string resolveKeystorePath(const std::optional<std::string>& configOpt,
                                const std::string& explicitPath = {});

std::expected<Json, std::string> loadConfigDoc(const std::string& path);
std::expected<void, std::string> writeConfigDocAtomic(const std::string& path, const Json& doc);
std::expected<void, std::string> validateEndpointsDoc(const Json& onebot);

std::expected<bool, std::string> parseBoolText(std::string_view value);
bool isValidSignApiKey(std::string_view key);
bool isValidSignUrl(std::string_view url);
bool isValidPlatform(std::string_view platform);

Json redactConfigForDisplay(const Json& doc);
Json redactEndpointForDisplay(const Json& endpoint);

} // namespace deepsuki::qqnt::cli::onebot
