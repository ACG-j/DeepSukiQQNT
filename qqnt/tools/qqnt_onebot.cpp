#include "onebot/arguments.hpp"
#include "onebot/process_stop.hpp"

import deepsuki.qqnt.logging.console_logger;

int main(int argc, char** argv) {
    using namespace deepsuki::qqnt::cli::onebot;
    const bool consoleTty = deepsuki::qqnt::logging::console().initConsole();
    installStopHandlers();
    return runCli(argc, argv, consoleTty);
}
