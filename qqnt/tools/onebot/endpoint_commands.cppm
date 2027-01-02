export module deepsuki.qqnt.cli.onebot:endpoint_commands;

import mcpplibs.cmdline;

export namespace deepsuki::qqnt::cli::onebot {

int cmdEndpointList(const mcpplibs::cmdline::ParsedArgs& p);
int cmdEndpointAdd(const mcpplibs::cmdline::ParsedArgs& p);
int cmdEndpointSet(const mcpplibs::cmdline::ParsedArgs& p);
int cmdEndpointToggle(const mcpplibs::cmdline::ParsedArgs& p, bool enabled);
int cmdEndpointRemove(const mcpplibs::cmdline::ParsedArgs& p);

} // namespace deepsuki::qqnt::cli::onebot
