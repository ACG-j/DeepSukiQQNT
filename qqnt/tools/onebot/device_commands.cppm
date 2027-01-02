export module deepsuki.qqnt.cli.onebot:device_commands;

import mcpplibs.cmdline;

export namespace deepsuki::qqnt::cli::onebot {

int cmdDeviceShow(const mcpplibs::cmdline::ParsedArgs& p);
int cmdDeviceRegenGuid(const mcpplibs::cmdline::ParsedArgs& p);
int cmdKeystoreStatus(const mcpplibs::cmdline::ParsedArgs& p);
int cmdKeystoreClear(const mcpplibs::cmdline::ParsedArgs& p);

} // namespace deepsuki::qqnt::cli::onebot
