export module deepsuki.qqnt.cli.onebot:config_file;

import std;
import :options;
import nlohmann.json;

export namespace deepsuki::qqnt::cli::onebot {

nlohmann::json buildConfigJson(const ServerCliOptions& opt);
bool applyConfigJson(const std::string& path, ServerCliOptions& opt, std::string& error);
int checkConfig(const ServerCliOptions& opt);
int initConfig(ServerCliOptions& opt);

} // namespace deepsuki::qqnt::cli::onebot
