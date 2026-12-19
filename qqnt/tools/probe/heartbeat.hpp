#pragma once

namespace deepsuki::qqnt::cli::probe {

struct Args;
class MsfLink;
void runHeartbeat(const Args& args, MsfLink& msf);

} // namespace deepsuki::qqnt::cli::probe
