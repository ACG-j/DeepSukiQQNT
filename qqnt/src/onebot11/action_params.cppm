module;
#include <cstdint>
#include <string>
#include <string_view>
#include <nlohmann/json_fwd.hpp>

export module deepsuki.qqnt.onebot11.action_params;

export namespace deepsuki::qqnt::onebot11 {

uint64_t getJsonU64(const nlohmann::json& obj, const char* key, uint64_t fallback = 0);
int64_t getJsonI64(const nlohmann::json& obj, const char* key, int64_t fallback = 0);
bool getJsonBool(const nlohmann::json& obj, const char* key, bool fallback = false);
std::string getJsonString(const nlohmann::json& obj, const char* key, std::string_view fallback = {});

} // namespace deepsuki::qqnt::onebot11
