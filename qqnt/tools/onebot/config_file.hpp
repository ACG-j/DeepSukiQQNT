#pragma once

#include <string>

import nlohmann.json;

namespace deepsuki::qqnt::cli::onebot {

struct ServerCliOptions;

nlohmann::json buildConfigJson(const ServerCliOptions& opt);
bool applyConfigJson(const std::string& path, ServerCliOptions& opt, std::string& error);
int checkConfig(const ServerCliOptions& opt);
int initConfig(ServerCliOptions& opt);

} // namespace deepsuki::qqnt::cli::onebot
