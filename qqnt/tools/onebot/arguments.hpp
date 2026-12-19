#pragma once

namespace deepsuki::qqnt::cli::onebot {

struct ServerCliOptions;
bool parseArgs(int argc, char** argv, ServerCliOptions& opt);

} // namespace deepsuki::qqnt::cli::onebot
