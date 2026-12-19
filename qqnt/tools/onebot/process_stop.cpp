#include "process_stop.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace deepsuki::qqnt::cli::onebot {

namespace {

// The handler must never lock or call condition_variable/atomic::notify.
// atomic_flag is guaranteed lock-free. A persistent flag also covers a stop
// that arrives during startup, before the main thread begins waiting.
constinit std::atomic_flag gStopRequested{};
std::atomic<int> gExitCode{0};


} // namespace

void requestStop(int exitCode) {
    if (exitCode != 0) {
        gExitCode.store(exitCode);
    }
    gStopRequested.test_and_set();
}

namespace {

#ifdef _WIN32
BOOL WINAPI consoleCtrlHandler(DWORD ctrlType) {
    switch (ctrlType) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            requestStop(0);
            return TRUE;
        default:
            return FALSE;
    }
}
#else
void posixSignalHandler(int) noexcept {
    gStopRequested.test_and_set();
}
#endif

} // namespace

void installStopHandlers() {
#ifdef _WIN32
    SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);
#else
    std::signal(SIGINT, posixSignalHandler);
    std::signal(SIGTERM, posixSignalHandler);
    std::signal(SIGPIPE, SIG_IGN);
#endif
}

bool stopRequested() {
    return gStopRequested.test();
}

void waitForStop() {
    // Bound the delay without relying on a non-signal-safe wake-up, or
    // losing a notification between checking a predicate and blocking.
    while (!gStopRequested.test()) {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
    }
}

int exitCode() {
    return gExitCode.load();
}

} // namespace deepsuki::qqnt::cli::onebot
