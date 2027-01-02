export module deepsuki.qqnt.cli.onebot:control_commands;

import mcpplibs.cmdline;

export namespace deepsuki::qqnt::cli::onebot {

int cmdControlCapabilities(const mcpplibs::cmdline::ParsedArgs& p);
int cmdControlStatus(const mcpplibs::cmdline::ParsedArgs& p);
int cmdControlLogs(const mcpplibs::cmdline::ParsedArgs& p);
int cmdControlLogin(const mcpplibs::cmdline::ParsedArgs& p);
int cmdControlLogout(const mcpplibs::cmdline::ParsedArgs& p);
int cmdControlQr(const mcpplibs::cmdline::ParsedArgs& p);
int cmdControlSuki(const mcpplibs::cmdline::ParsedArgs& p);

} // namespace deepsuki::qqnt::cli::onebot
