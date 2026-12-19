#pragma once

namespace deepsuki::qqnt::cli::onebot {

// The process owns the persistent signal flag. Install handlers before parsing.
void installStopHandlers();
void requestStop(int exitCode = 0);
bool stopRequested();
void waitForStop();
int exitCode();

} // namespace deepsuki::qqnt::cli::onebot
