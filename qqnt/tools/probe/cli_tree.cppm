module;

#include "deepsuki/qqnt/version.hpp"

export module deepsuki.qqnt.cli.probe_tree;

import std;
import mcpplibs.cmdline;

export namespace deepsuki::qqnt::cli::probe {

using ProbeActionFn = std::function<int(const mcpplibs::cmdline::ParsedArgs&)>;

[[nodiscard]] inline mcpplibs::cmdline::App buildProbeCli(ProbeActionFn action = {}) {
    using namespace mcpplibs::cmdline;

    App app("qqnt_probe");
    (void)app.version(std::string(kFrameworkVersion))
        .description("Offline-first QQNT MSF and QR protocol probe")
        .help_options({.groups_as_sections = true, .help_command = true, .layout = HelpLayout::compact})
        .completion({.command = "completions", .entry = "__complete", .group = "Tools"})
        .option(Option("dry-run").help("Build and inspect frames without network"))
        .option(Option("sign-url").takes_value().value_name("URL").help("qsign URL (default 127.0.0.1:18080/sign)"))
        .option(Option("host").takes_value().value_name("H").help("MSF host (default msfwifi.3g.qq.com)"))
        .option(Option("port").value_type<std::uint16_t>().value_name("P").help("MSF port (default 8080)"))
        .option(Option("proxy").takes_value().value_name("HOST:PORT").help("HTTP CONNECT proxy (default 127.0.0.1:17897)"))
        .option(Option("direct").help("Connect without a proxy"))
        .option(Option("heartbeat-only").level(Level::more).help("Skip the QR login request"))
        .option(Option("qr-only").level(Level::more).help("Skip heartbeat"))
        .option(Option("observe-poll").level(Level::more).help("Run experimental QR status polling"))
        .option(Option("poll-count").value_type<int>().value_name("N").level(Level::more)
                    .help("Status poll count (default 1, max 20)"))
        .option(Option("poll-interval").value_type<int>().value_name("N").level(Level::more)
                    .help("Seconds between polls (default 2)"))
        .option(Option("uin").takes_value().value_name("U").level(Level::expert).help("Placeholder uin (default 0)"))
        .option(Option("seq").value_type<std::int32_t>().value_name("N").level(Level::expert)
                    .help("int32 sequence seed"))
        .option(Option("qr-cmd").takes_value().value_name("CMD").level(Level::expert)
                    .help("QR command (default wtlogin.trans_emp)"))
        .option(Option("wait").value_type<int>().value_name("N").level(Level::expert)
                    .help("Response wait seconds (default 8)"))
        .option(Option("sign-wait").value_type<int>().value_name("N").level(Level::expert)
                    .help("qsign wait seconds (default 120)"))
        .example("qqnt_probe --dry-run")
        .example("qqnt_probe --direct --heartbeat-only");
    if (action) {
        (void)app.action(std::move(action));
    }
    return app;
}

} // namespace deepsuki::qqnt::cli::probe
