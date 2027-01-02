import deepsuki.qqnt.cli.onebot;
import deepsuki.qqnt.logging.console_logger;

int main(int argc, char** argv) {
    using namespace deepsuki::qqnt::cli::onebot;
    const bool consoleTty = deepsuki::qqnt::logging::console().initConsole();
    installStopHandlers();
    return runCli(argc, argv, consoleTty);
}
