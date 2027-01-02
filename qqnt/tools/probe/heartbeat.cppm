export module deepsuki.qqnt.cli.probe:heartbeat;

import :arguments;
import :msf_link;

export namespace deepsuki::qqnt::cli::probe {

void runHeartbeat(const Args& args, MsfLink& msf);

} // namespace deepsuki::qqnt::cli::probe
