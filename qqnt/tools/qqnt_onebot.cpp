#include "onebot/arguments.hpp"
#include "onebot/config_file.hpp"
#include "onebot/options.hpp"
#include "onebot/process_stop.hpp"
#include "onebot/run_server.hpp"
#include "deepsuki/qqnt/logging/console_logger.hpp"

int main(int argc, char** argv) {
    using namespace deepsuki::qqnt::cli::onebot;
    const bool consoleTty = deepsuki::qqnt::logging::console().initConsole();
    installStopHandlers();

    ServerCliOptions opt;
    if (!parseArgs(argc, argv, opt)) return 2;
    if (opt.checkConfig) return checkConfig(opt);
    if (!opt.initConfigPath.empty()) return initConfig(opt);
    return runServer(opt, consoleTty);
}
