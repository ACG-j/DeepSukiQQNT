#pragma once

#include <string>

namespace deepsuki::qqnt::cli::onebot {

struct ServerCliOptions;

bool applyConfigJson(const std::string& path, ServerCliOptions& opt, std::string& error);
int checkConfig(const ServerCliOptions& opt);
int initConfig(ServerCliOptions& opt);

} // namespace deepsuki::qqnt::cli::onebot
