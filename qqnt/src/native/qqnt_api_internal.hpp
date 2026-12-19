#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "deepsuki/qqnt/native/qqnt_api.h"


namespace deepsuki::qqnt::native_detail {

struct NativeCreateConfig {
    session::BotSessionConfig session;
    bool sukiCommand{true};
    bool reportSelfMessage{false};
};

[[nodiscard]] std::expected<NativeCreateConfig, std::string> parseCreateConfig(const char* config_json);
[[nodiscard]] std::expected<onebot11::OneBot11Config, std::string> parseOneBot11Config(const char* config_json);
[[nodiscard]] std::expected<milky::MilkyConfig, std::string> parseMilkyConfig(const char* config_json);

[[nodiscard]] runtime::BotClientCallbacks makeBotClientCallbacks(
    ds_qqnt_event_cb event_cb,
    void* user_data,
    bool report_self_message,
    std::function<uint64_t()> get_uin);

}  // namespace deepsuki::qqnt::native_detail
