#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

import deepsuki.qqnt.cli.onebot_tree;
import deepsuki.qqnt.cli.probe_tree;
import mcpplibs.cmdline;

using namespace mcpplibs::cmdline;

TEST_CASE("qqnt_onebot cmdline tree separates common, more, and expert levels", "[cli]") {
    auto app = deepsuki::qqnt::cli::onebot::buildOneBotCli();

    const auto commonHelp = app.help_text("qqnt_onebot", Level::common);
    CHECK(commonHelp.contains("run"));
    CHECK(commonHelp.contains("config"));
    CHECK(commonHelp.contains("endpoint"));
    CHECK(commonHelp.contains("control"));
    CHECK(commonHelp.contains("version"));
    CHECK(commonHelp.contains("--sign-url"));
    CHECK_FALSE(commonHelp.contains("--http-port"));
    CHECK_FALSE(commonHelp.contains("--msf-host"));
    CHECK_FALSE(commonHelp.contains("Account:"));
    CHECK_FALSE(commonHelp.contains("  device    "));
    CHECK_FALSE(commonHelp.contains("  keystore  "));

    const auto moreHelp = app.help_text("qqnt_onebot", Level::more);
    CHECK(moreHelp.contains("Account:"));
    CHECK(moreHelp.contains("device"));
    CHECK(moreHelp.contains("keystore"));
    CHECK(moreHelp.contains("--http-port"));
    CHECK_FALSE(moreHelp.contains("--msf-host"));

    const auto expertHelp = app.help_text("qqnt_onebot", Level::expert);
    CHECK(expertHelp.contains("--msf-host"));
    CHECK(expertHelp.contains("--sso-heartbeat"));
}

TEST_CASE("qqnt_onebot cmdline parsing, aliases, synonyms, and errors", "[cli]") {
    auto app = deepsuki::qqnt::cli::onebot::buildOneBotCli();

    auto runParsed = app.parse_silent(Argv{"qqnt_onebot", "run", "-c", "tmp.json", "--http-port", "5799", "--defer-login"});
    REQUIRE(runParsed.has_value());
    CHECK(runParsed->subcommand_name() == std::string_view{"run"});
    auto sub = runParsed->subcommand();
    REQUIRE(sub.has_value());
    CHECK(sub->get().value("config").value_or("") == "tmp.json");
    CHECK(sub->get().value_as<std::uint16_t>("http-port").value_or(0) == 5799);
    CHECK(sub->get().is_flag_set("defer-login"));

    auto epLs = app.parse_silent(Argv{"qqnt_onebot", "endpoint", "ls"});
    REQUIRE(epLs.has_value());
    CHECK(epLs->subcommand_name() == std::string_view{"endpoint"});

    auto epRm = app.parse_silent(Argv{"qqnt_onebot", "endpoint", "rm", "main"});
    REQUIRE(epRm.has_value());
    CHECK(epRm->subcommand_name() == std::string_view{"endpoint"});

    auto badFmt = app.parse_silent(Argv{"qqnt_onebot", "run", "--post-format", "xml"});
    CHECK_FALSE(badFmt.has_value());
    CHECK(badFmt.error().is_error());

    auto badPort = app.parse_silent(Argv{"qqnt_onebot", "run", "--http-port", "not-a-number"});
    CHECK_FALSE(badPort.has_value());
    CHECK(badPort.error().is_error());

    auto synStart = app.parse_silent(Argv{"qqnt_onebot", "start"});
    CHECK_FALSE(synStart.has_value());
    CHECK(synStart.error().hint.contains("run"));

    auto synStatus = app.parse_silent(Argv{"qqnt_onebot", "status"});
    CHECK_FALSE(synStatus.has_value());
    CHECK(synStatus.error().hint.contains("control status"));

    auto helpRes = app.parse_silent(Argv{"qqnt_onebot", "--help"});
    CHECK_FALSE(helpRes.has_value());
    CHECK_FALSE(helpRes.error().is_error());

    auto issues = lint(app, {.max_description = 48, .max_option_help = 60, .ascii_only = true});
    for (const auto& issue : issues) {
        std::cerr << "lint: " << issue << '\n';
    }
    CHECK(issues.empty());
}

TEST_CASE("qqnt_onebot embedded agent skill sheets agree with CLI tree", "[cli]") {
    auto app = deepsuki::qqnt::cli::onebot::buildOneBotCli();

    auto problems = deepsuki::qqnt::cli::onebot::checkAgentSkills(app);
    for (const auto& line : problems) {
        std::cerr << "skill check: " << line << '\n';
    }
    CHECK(problems.empty());

    const auto rootHelp = app.help_text("qqnt_onebot", Level::common);
    CHECK(rootHelp.contains("--agent-skill-doc"));
    const auto runHelp = app.help_text_at("run");
    REQUIRE(runHelp.has_value());
    CHECK(runHelp->contains("--agent-skill-doc"));

    auto topicRes = app.parse_silent(Argv{"qqnt_onebot", "--agent-skill-doc", "configuration"});
    REQUIRE(topicRes.has_value());
    CHECK(topicRes->is_flag_set("agent-skill-doc"));
    CHECK(topicRes->positional(0) == "configuration");

    auto unknownWord = app.parse_silent(Argv{"qqnt_onebot", "not-a-real-cmd"});
    CHECK_FALSE(unknownWord.has_value());
    CHECK(unknownWord.error().is_error());
}

TEST_CASE("qqnt_probe cmdline tree separates levels and passes lint", "[cli]") {
    auto app = deepsuki::qqnt::cli::probe::buildProbeCli();

    const auto commonHelp = app.help_text("qqnt_probe", Level::common);
    CHECK(commonHelp.contains("--dry-run"));
    CHECK_FALSE(commonHelp.contains("--observe-poll"));
    CHECK_FALSE(commonHelp.contains("--qr-cmd"));

    const auto moreHelp = app.help_text("qqnt_probe", Level::more);
    CHECK(moreHelp.contains("--observe-poll"));
    CHECK_FALSE(moreHelp.contains("--qr-cmd"));

    const auto expertHelp = app.help_text("qqnt_probe", Level::expert);
    CHECK(expertHelp.contains("--qr-cmd"));

    auto parsed = app.parse_silent(Argv{"qqnt_probe", "--direct", "--dry-run", "--poll-count", "3"});
    REQUIRE(parsed.has_value());
    CHECK(parsed->is_flag_set("direct"));
    CHECK(parsed->is_flag_set("dry-run"));
    CHECK(parsed->value_as<int>("poll-count").value_or(0) == 3);

    auto issues = lint(app, {.max_description = 48, .max_option_help = 60, .ascii_only = true});
    for (const auto& issue : issues) {
        std::cerr << "probe lint: " << issue << '\n';
    }
    CHECK(issues.empty());
}
