module;

#include "deepsuki/qqnt/version.hpp"

export module deepsuki.qqnt.cli.onebot_tree;

import std;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;
import qqnt_onebot.skills;

export namespace deepsuki::qqnt::cli::onebot {

using ActionFn = std::function<int(const mcpplibs::cmdline::ParsedArgs&)>;

struct OneBotCliHandlers {
    ActionFn run{};
    ActionFn version{};
    ActionFn config_init{};
    ActionFn config_check{};
    ActionFn config_show{};
    ActionFn config_get{};
    ActionFn config_set{};
    ActionFn config_unset{};
    ActionFn endpoint_list{};
    ActionFn endpoint_add{};
    ActionFn endpoint_set{};
    ActionFn endpoint_enable{};
    ActionFn endpoint_disable{};
    ActionFn endpoint_remove{};
    ActionFn device_show{};
    ActionFn device_regen_guid{};
    ActionFn keystore_status{};
    ActionFn keystore_clear{};
    ActionFn control_capabilities{};
    ActionFn control_status{};
    ActionFn control_logs{};
    ActionFn control_login{};
    ActionFn control_logout{};
    ActionFn control_qr{};
    ActionFn control_suki{};
};

inline std::vector<std::string> skillTopics() {
    return {"configuration"};
}

inline std::vector<std::string> rootSkillCommands() {
    return {"run", "config", "endpoint", "device", "keystore", "control", "version"};
}

inline void attachAction(mcpplibs::cmdline::App& cmd, const ActionFn& fn) {
    if (fn) {
        (void)cmd.action(fn);
    }
}

namespace detail {

using mcpplibs::cmdline::App;
using mcpplibs::cmdline::Arg;
using mcpplibs::cmdline::Level;
using mcpplibs::cmdline::Option;
using mcpplibs::cmdline::ValueHint;

inline void addServerOptions(App& cmd) {
    (void)cmd
        .option(Option("init-config").value_hint(ValueHint::file).value_name("PATH")
                    .help("Write template JSON config and exit"))
        .option(Option("check-config").help("Validate configuration and exit"))
        .option(Option("sign-url").takes_value().value_name("URL")
                    .help("qsign URL (default 127.0.0.1:18080/sign)"))
        .option(Option("sign-api-key").takes_value().value_name("KEY")
                    .help("qsign API key (env overrides)"))
        .option(Option("platform").values({"linux-latest", "windows-latest", "linux", "windows", "macos"})
                    .value_name("P").help("QQ client profile (default linux-latest)"))
        .option(Option("device-name").takes_value().value_name("NAME")
                    .help("Virtual device name (default DeepSuki-QQNT)"))
        .option(Option("keystore").value_hint(ValueHint::file).value_name("PATH")
                    .help("Login ticket file (default keystore.json)"))
        .option(Option("no-auto-login").help("Ignore saved keystore and show QR code"))
        .option(Option("defer-login").help("Wait for mgmt request before QR login"))
        .option(Option("qr-file").value_hint(ValueHint::file).value_name("PATH")
                    .help("Output QR PNG path (default qrcode.png)"))
        .option(Option("qr-style").values({"color", "plain", "ascii"}).value_name("STYLE")
                    .help("Terminal QR style (color|plain|ascii)"))
        .option(Option("host").takes_value().value_name("IP").level(Level::more)
                    .help("OneBot listen address (default 127.0.0.1)"))
        .option(Option("http-port").value_type<std::uint16_t>().value_name("PORT").level(Level::more)
                    .help("OneBot HTTP API port (default 5700)"))
        .option(Option("ws-port").value_type<std::uint16_t>().value_name("PORT").level(Level::more)
                    .help("OneBot Forward WS port (default 6700)"))
        .option(Option("share-port").level(Level::more)
                    .help("Serve HTTP and WS on --http-port"))
        .option(Option("no-http").level(Level::more).help("Disable OneBot HTTP API listener"))
        .option(Option("no-ws").level(Level::more).help("Disable OneBot Forward WS listener"))
        .option(Option("token").takes_value().value_name("TOKEN").level(Level::more)
                    .help("OneBot 11 access_token"))
        .option(Option("post-format").values({"array", "cq", "string"}).value_name("FMT").level(Level::more)
                    .help("Message format: array|cq (default array)"))
        .option(Option("reverse-ws").takes_value().multiple().value_name("URL").level(Level::more)
                    .help("Add Reverse WS URL (repeatable)"))
        .option(Option("webhook").takes_value().multiple().value_name("URL").level(Level::more)
                    .help("Add HTTP Webhook URL (repeatable)"))
        .option(Option("webhook-secret").takes_value().value_name("SECRET").level(Level::more)
                    .help("HMAC-SHA1 secret for HTTP Webhooks"))
        .option(Option("heartbeat-ms").value_type<std::uint32_t>().value_name("N").level(Level::more)
                    .help("Heartbeat interval ms (default 30000)"))
        .option(Option("no-heartbeat").level(Level::more).help("Disable OneBot heartbeat events"))
        .option(Option("suki-command").level(Level::more).help("Enable built-in #suki command"))
        .option(Option("no-suki-command").level(Level::more).help("Disable built-in #suki command"))
        .option(Option("auto-save-flash").level(Level::more).help("Auto-save received flash images"))
        .option(Option("no-auto-save-flash").level(Level::more).help("Do not save flash images"))
        .option(Option("flash-save-dir").value_hint(ValueHint::directory).value_name("DIR").level(Level::more)
                    .help("Directory for saved flash images"))
        .option(Option("keep-qr").level(Level::more).help("Keep QR PNG after login finishes"))
        .option(Option("qr-ascii").level(Level::more).help("Render terminal QR with 7-bit ASCII"))
        .option(Option("qr-no-color").level(Level::more).help("Render half-blocks without ANSI colors"))
        .option(Option("qr-color").level(Level::more).help("Force ANSI colors for terminal QR"))
        .option(Option("no-auto-refresh").level(Level::more).help("Stop instead of refreshing expired QR"))
        .option(Option("mgmt-host").takes_value().value_name("HOST").level(Level::more)
                    .help("Management HTTP host (env overrides)"))
        .option(Option("mgmt-port").value_type<std::uint16_t>().value_name("PORT").level(Level::more)
                    .help("Management HTTP port (env overrides)"))
        .option(Option("mgmt-token").takes_value().value_name("TOKEN").level(Level::more)
                    .help("Management API token (env overrides)"))
        .option(Option("msf-host").takes_value().value_name("HOST").level(Level::expert)
                    .help("QQ MSF host (default msfwifi.3g.qq.com)"))
        .option(Option("msf-port").value_type<std::uint16_t>().value_name("PORT").level(Level::expert)
                    .help("QQ MSF port (default 8080)"))
        .option(Option("proxy").takes_value().value_name("HOST:PORT").level(Level::expert)
                    .help("HTTP CONNECT proxy (default direct)"))
        .option(Option("guid").takes_value().value_name("32_HEX").level(Level::expert)
                    .help("Fixed 16-byte device GUID in hex"))
        .option(Option("max-refresh").value_type<int>().value_name("N").level(Level::expert)
                    .help("Max QR refreshes on expiry (default 5)"))
        .option(Option("qr-lifetime").value_type<int>().value_name("SEC").level(Level::expert)
                    .help("QR lifetime seconds (default 120)"))
        .option(Option("qr-poll-interval").value_type<int>().value_name("SEC").level(Level::expert)
                    .help("QR poll interval seconds (default 2)"))
        .option(Option("sso-heartbeat").value_type<int>().value_name("SEC").level(Level::expert)
                    .help("SSO heartbeat seconds (default 270)"));
}

inline void addEndpointOptions(App& cmd, bool allowClear) {
    (void)cmd
        .option(Option("host").takes_value().value_name("IP").help("Listen IP for forward endpoints"))
        .option(Option("port").value_type<std::uint16_t>().value_name("PORT").help("Listen port for forward endpoints"))
        .option(Option("url").takes_value().value_name("URL").help("Target URL for reverse endpoints"))
        .option(Option("token").takes_value().value_name("TOKEN").help("OneBot access_token"))
        .option(Option("webhook-secret").takes_value().value_name("SECRET").help("HMAC-SHA1 secret for reverse_http"))
        .option(Option("post-format").values({"array", "cq", "string"}).value_name("FMT")
                    .help("Message format (array|cq|string)"))
        .option(Option("heartbeat-ms").value_type<std::uint32_t>().value_name("MS").help("Heartbeat interval ms"))
        .option(Option("reconnect-ms").value_type<std::uint32_t>().value_name("MS").help("Reconnect ms for reverse_ws"))
        .option(Option("no-heartbeat").help("Disable heartbeat meta events"))
        .option(Option("report-self").help("Report self messages"));
    if (allowClear) {
        (void)cmd
            .option(Option("enable").help("Enable this endpoint"))
            .option(Option("disable").help("Disable this endpoint"))
            .option(Option("enable-heartbeat").help("Enable heartbeat meta events"))
            .option(Option("no-report-self").help("Do not report self messages"))
            .option(Option("clear-token").help("Clear access_token"))
            .option(Option("clear-webhook-secret").help("Clear webhook_secret"));
    }
}

inline void addManagementOptions(App& cmd) {
    (void)cmd
        .option(Option("mgmt-url").takes_value().value_name("URL").help("Management API base URL"))
        .option(Option("mgmt-host").takes_value().value_name("HOST").help("Management API host (default 127.0.0.1)"))
        .option(Option("mgmt-port").value_type<std::uint16_t>().value_name("PORT")
                    .help("Management API port (default 6098)"))
        .option(Option("mgmt-token").takes_value().value_name("TOKEN")
                    .help("Management bearer token (env overrides)"));
}

} // namespace detail

[[nodiscard]] inline mcpplibs::cmdline::App buildOneBotCli(const OneBotCliHandlers& handlers = {}) {
    using namespace mcpplibs::cmdline;

    App app("qqnt_onebot");
    (void)app.version(std::string(kFrameworkVersion))
        .description("DeepSuki QQNT OneBot 11 server and CLI")
        .help_options({.groups_as_sections = true, .help_command = true, .layout = HelpLayout::compact})
        .completion({.command = "completions", .entry = "__complete", .group = "Tools"})
        .synonyms({
            {"start", "run"},
            {"serve", "run"},
            {"up", "run"},
            {"cfg", "config"},
            {"endpoints", "endpoint"},
            {"status", "control status"},
            {"login", "control login"},
            {"logout", "control logout"},
        })
        .option(Option("config").short_name('c').global().value_hint(ValueHint::file).value_name("PATH")
                    .help("Load or manage JSON configuration file"))
        .example("qqnt_onebot --config config.json")
        .example("qqnt_onebot --check-config -c config.json")
        .example("qqnt_onebot --agent-skill-doc configuration");
    detail::addServerOptions(app);
    attachAction(app, handlers.run);

    App runCmd("run");
    (void)runCmd.group("Serving").description("Start the OneBot 11 server")
        .example("qqnt_onebot run -c config.json")
        .example("qqnt_onebot run -c config.json --defer-login")
        .related({"config", "endpoint", "control"});
    detail::addServerOptions(runCmd);
    attachAction(runCmd, handlers.run);
    (void)app.subcommand(std::move(runCmd));

    App cfgInit("init");
    (void)cfgInit.description("Write a template JSON config file")
        .arg(Arg("path").value_hint(ValueHint::file).help("Output config path"))
        .option(Option("force").short_name('f').help("Overwrite existing config file"))
        .option(Option("platform").values({"linux-latest", "windows-latest", "linux", "windows", "macos"})
                    .value_name("P").help("QQ client profile"))
        .option(Option("device-name").takes_value().value_name("NAME").help("Virtual device name"))
        .option(Option("sign-url").takes_value().value_name("URL").help("Initial qsign endpoint URL"))
        .option(Option("guid").takes_value().value_name("32_HEX").help("Fixed 16-byte device GUID in hex"));
    attachAction(cfgInit, handlers.config_init);

    App cfgCheck("check");
    (void)cfgCheck.description("Validate a config file without connecting")
        .arg(Arg("path").value_hint(ValueHint::file).help("Config file path"));
    attachAction(cfgCheck, handlers.config_check);

    App cfgShow("show");
    (void)cfgShow.description("Show sanitized configuration summary")
        .option(Option("json").help("Emit sanitized JSON"));
    attachAction(cfgShow, handlers.config_show);

    App cfgGet("get");
    (void)cfgGet.description("Read a single config setting")
        .arg(Arg("key").required().help("Setting path (<section>.<field>)"));
    attachAction(cfgGet, handlers.config_get);

    App cfgSet("set");
    (void)cfgSet.description("Set and validate a qq.* or qr.* setting")
        .arg(Arg("key").required().help("Setting path (<section>.<field>)"))
        .arg(Arg("value").required().help("New value ('random' for qq.guid)"));
    attachAction(cfgSet, handlers.config_set);

    App cfgUnset("unset");
    (void)cfgUnset.description("Remove a qq.* or qr.* setting")
        .arg(Arg("key").required().help("Setting path (<section>.<field>)"));
    attachAction(cfgUnset, handlers.config_unset);

    App configCmd("config");
    (void)configCmd.group("Configuration").description("Create, inspect, and edit config.json")
        .subcommand(std::move(cfgInit))
        .subcommand(std::move(cfgCheck))
        .subcommand(std::move(cfgShow))
        .subcommand(std::move(cfgGet))
        .subcommand(std::move(cfgSet))
        .subcommand(std::move(cfgUnset))
        .example("qqnt_onebot config init config.json")
        .example("qqnt_onebot config check config.json")
        .example("qqnt_onebot config show --json")
        .related({"endpoint", "device", "run"});
    (void)app.subcommand(std::move(configCmd));

    App epList("list");
    (void)epList.alias("ls").description("List configured OneBot endpoints")
        .option(Option("json").help("Emit sanitized JSON"));
    attachAction(epList, handlers.endpoint_list);

    App epAdd("add");
    (void)epAdd.description("Add a new OneBot endpoint")
        .arg(Arg("name").required().help("Unique endpoint name"))
        .option(Option("type").values({"http", "ws", "http_ws", "reverse_ws", "reverse_http"})
                    .value_name("TYPE").help("Endpoint type"))
        .option(Option("disabled").help("Create the endpoint disabled"));
    detail::addEndpointOptions(epAdd, false);
    attachAction(epAdd, handlers.endpoint_add);

    App epSet("set");
    (void)epSet.description("Modify an existing OneBot endpoint")
        .arg(Arg("name").required().help("Endpoint name"));
    detail::addEndpointOptions(epSet, true);
    attachAction(epSet, handlers.endpoint_set);

    App epEnable("enable");
    (void)epEnable.description("Enable a configured endpoint").arg(Arg("name").required().help("Endpoint name"));
    attachAction(epEnable, handlers.endpoint_enable);

    App epDisable("disable");
    (void)epDisable.description("Disable a configured endpoint").arg(Arg("name").required().help("Endpoint name"));
    attachAction(epDisable, handlers.endpoint_disable);

    App epRemove("remove");
    (void)epRemove.alias("rm").description("Remove an endpoint from config.json")
        .arg(Arg("name").required().help("Endpoint name"));
    attachAction(epRemove, handlers.endpoint_remove);

    App endpointCmd("endpoint");
    (void)endpointCmd.group("Endpoints").description("Manage OneBot 11 endpoints")
        .subcommand(std::move(epList))
        .subcommand(std::move(epAdd))
        .subcommand(std::move(epSet))
        .subcommand(std::move(epEnable))
        .subcommand(std::move(epDisable))
        .subcommand(std::move(epRemove))
        .example("qqnt_onebot endpoint list")
        .example("qqnt_onebot endpoint add main --type http --port 5700")
        .related({"config", "run"});
    (void)app.subcommand(std::move(endpointCmd));

    App devShow("show");
    (void)devShow.description("Show platform, device name, and GUID")
        .option(Option("json").help("Emit JSON"));
    attachAction(devShow, handlers.device_show);

    App devRegen("regen-guid");
    (void)devRegen.description("Generate and save a new random GUID")
        .option(Option("yes").short_name('y').help("Confirm changing device identity"));
    attachAction(devRegen, handlers.device_regen_guid);

    App deviceCmd("device");
    (void)deviceCmd.group("Account").level(Level::more)
        .description("Inspect or regenerate device identity")
        .subcommand(std::move(devShow))
        .subcommand(std::move(devRegen))
        .example("qqnt_onebot device show")
        .example("qqnt_onebot device regen-guid --yes")
        .related({"config", "keystore"});
    (void)app.subcommand(std::move(deviceCmd));

    App ksStatus("status");
    (void)ksStatus.description("Show keystore metadata without secrets")
        .option(Option("path").value_hint(ValueHint::file).value_name("PATH").help("Keystore file path"))
        .option(Option("json").help("Emit JSON"));
    attachAction(ksStatus, handlers.keystore_status);

    App ksClear("clear");
    (void)ksClear.description("Remove the saved keystore file")
        .option(Option("path").value_hint(ValueHint::file).value_name("PATH").help("Keystore file path"))
        .option(Option("yes").short_name('y').help("Confirm deleting the keystore"));
    attachAction(ksClear, handlers.keystore_clear);

    App keystoreCmd("keystore");
    (void)keystoreCmd.group("Account").level(Level::more)
        .description("Inspect or clear saved login tickets")
        .subcommand(std::move(ksStatus))
        .subcommand(std::move(ksClear))
        .example("qqnt_onebot keystore status")
        .example("qqnt_onebot keystore clear --yes")
        .related({"device", "control", "config"});
    (void)app.subcommand(std::move(keystoreCmd));

    App ctlCaps("capabilities");
    (void)ctlCaps.description("Show management API capabilities");
    detail::addManagementOptions(ctlCaps);
    attachAction(ctlCaps, handlers.control_capabilities);

    App ctlStatus("status");
    (void)ctlStatus.description("Show login state and active sign URL")
        .option(Option("json").help("Emit JSON"));
    detail::addManagementOptions(ctlStatus);
    attachAction(ctlStatus, handlers.control_status);

    App ctlLogs("logs");
    (void)ctlLogs.description("Fetch recent redacted session events")
        .option(Option("limit").value_type<std::size_t>().value_name("N").help("Max trailing entries (default 50)"))
        .option(Option("json").help("Emit JSON"));
    detail::addManagementOptions(ctlLogs);
    attachAction(ctlLogs, handlers.control_logs);

    App ctlLogin("login");
    (void)ctlLogin.description("Start QR login when idle or expired");
    detail::addManagementOptions(ctlLogin);
    attachAction(ctlLogin, handlers.control_login);

    App ctlLogout("logout");
    (void)ctlLogout.description("Log out and remove saved credentials")
        .option(Option("no-login").help("Do not start new QR login"));
    detail::addManagementOptions(ctlLogout);
    attachAction(ctlLogout, handlers.control_logout);

    App ctlQr("qr");
    (void)ctlQr.description("Download active login QR code PNG")
        .option(Option("output").short_name('o').value_hint(ValueHint::file).value_name("PATH")
                    .help("Output PNG path (default qrcode.png)"));
    detail::addManagementOptions(ctlQr);
    attachAction(ctlQr, handlers.control_qr);

    App ctlSuki("suki");
    (void)ctlSuki.description("Inspect or toggle built-in #suki command")
        .arg(Arg("state").values({"on", "off"}).help("New state (omit to query)"));
    detail::addManagementOptions(ctlSuki);
    attachAction(ctlSuki, handlers.control_suki);

    App controlCmd("control");
    (void)controlCmd.group("Control").description("Control a running instance via mgmt API")
        .subcommand(std::move(ctlCaps))
        .subcommand(std::move(ctlStatus))
        .subcommand(std::move(ctlLogs))
        .subcommand(std::move(ctlLogin))
        .subcommand(std::move(ctlLogout))
        .subcommand(std::move(ctlQr))
        .subcommand(std::move(ctlSuki))
        .example("qqnt_onebot control status")
        .example("qqnt_onebot control qr -o qrcode.png")
        .related({"run", "config"});
    (void)app.subcommand(std::move(controlCmd));

    App versionCmd("version");
    (void)versionCmd.group("Tools").description("Print DeepSukiQQNT version")
        .example("qqnt_onebot version")
        .related({"run", "config"});
    attachAction(versionCmd, handlers.version);
    (void)app.subcommand(std::move(versionCmd));

    agent_skills::install_default(app, qqnt_onebot::skills::sheets, {
        .help = "Print the command's skill for agents",
        .root_commands = rootSkillCommands(),
        .topics = skillTopics(),
    });

    return app;
}

[[nodiscard]] inline std::vector<std::string> checkAgentSkills(const mcpplibs::cmdline::App& app) {
    return mcpplibs::cmdline::agent_skills::check(app, qqnt_onebot::skills::sheets, {
        .ascii_only = true,
        .max_lines = 100,
        .options_named = true,
        .topics = skillTopics(),
    });
}

} // namespace deepsuki::qqnt::cli::onebot
