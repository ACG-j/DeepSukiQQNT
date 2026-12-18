#include <catch2/catch_test_macros.hpp>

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
