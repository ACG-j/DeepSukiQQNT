#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>
#include "deepsuki/qqnt/logging/event_log.hpp"

using namespace deepsuki::qqnt;

TEST_CASE("Event log keeps a bounded ordered snapshot and reports dropped entries", "[logging]") {
    logging::EventLog log(2);
    log.append("info", "first", "session");
    log.append("warn", "second", "security");
    log.append("error", "third", "session");
    const auto snapshot = log.snapshot();
    REQUIRE(snapshot["capacity"] == 2);
    REQUIRE(snapshot["dropped"] == 1);
    REQUIRE(snapshot["items"].size() == 2);
    CHECK(snapshot["items"][0]["message"] == "second");
    CHECK(snapshot["items"][0]["category"] == "security");
    CHECK(snapshot["items"][1]["sequence"] == 3);
    CHECK(snapshot["items"][1]["time_ms"].is_number_integer());
}

TEST_CASE("Event log snapshots own their values and count drops at zero capacity", "[logging]") {
    logging::EventLog disabled(0);
    disabled.append("warn", "ignored");
    const auto empty = disabled.snapshot();
    CHECK(empty.at("items").empty());
    CHECK(empty.at("capacity") == 0);
    CHECK(empty.at("dropped") == 1);

    logging::EventLog log(1);
    log.append("info", "before");
    const auto first = log.snapshot();
    log.append("info", "after");
    const auto second = log.snapshot();
    CHECK(first.at("items").at(0).at("message") == "before");
    CHECK(first.at("items").at(0).at("category") == "session");
    CHECK(first.at("dropped") == 0);
    CHECK(second.at("items").at(0).at("sequence") == 2);
    CHECK(second.at("dropped") == 1);
}
