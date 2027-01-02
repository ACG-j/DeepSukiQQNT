export module deepsuki.qqnt.cli.onebot:config_commands;

import mcpplibs.cmdline;

export namespace deepsuki::qqnt::cli::onebot {

int cmdConfigInit(const mcpplibs::cmdline::ParsedArgs& p);
int cmdConfigCheck(const mcpplibs::cmdline::ParsedArgs& p);
int cmdConfigShow(const mcpplibs::cmdline::ParsedArgs& p);
int cmdConfigGet(const mcpplibs::cmdline::ParsedArgs& p);
int cmdConfigSet(const mcpplibs::cmdline::ParsedArgs& p);
int cmdConfigUnset(const mcpplibs::cmdline::ParsedArgs& p);

} // namespace deepsuki::qqnt::cli::onebot
