#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/session/credential_store.hpp"

#include "deepsuki/qqnt/session/keystore_file.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <algorithm>
#include <array>
#include <type_traits>
#include <vector>

using namespace deepsuki::qqnt;

TEST_CASE("session credentials validate and retain the last accepted set", "[session][credentials]") {
    static_assert(!std::is_copy_constructible_v<session::CredentialStore>);
    static_assert(!std::is_move_constructible_v<session::CredentialStore>);
    session::CredentialStore store;
    const std::array<std::uint8_t, 3> a2{1, 2, 3};
    const std::array<std::uint8_t, 2> d2{4, 5};
    const std::array<std::uint8_t, 16> key{6, 7, 8};
    const std::array<std::uint8_t, 15> shortKey{};

    REQUIRE_FALSE(store.hasCredentials());
    REQUIRE(store.a2().empty());
    REQUIRE(store.d2Key().empty());
    REQUIRE(store.replace(a2, d2, key).has_value());
    REQUIRE(store.hasCredentials());
    REQUIRE(std::ranges::equal(store.a2(), a2));
    REQUIRE(std::ranges::equal(store.d2(), d2));
    REQUIRE(std::ranges::equal(store.d2Key(), key));

    auto result = store.replace({}, d2, key);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error() == session::CredentialError::EmptyA2);
    result = store.replace(a2, {}, key);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error() == session::CredentialError::EmptyD2);
    result = store.replace(a2, d2, shortKey);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error() == session::CredentialError::InvalidD2KeyLength);
    const std::vector<std::uint8_t> oversized(4097, 0);
    result = store.replace(oversized, d2, key);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error() == session::CredentialError::TicketTooLarge);
    REQUIRE(std::ranges::equal(store.a2(), a2));
    REQUIRE(std::ranges::equal(store.d2(), d2));
    REQUIRE(std::ranges::equal(store.d2Key(), key));

    // Replacing from the store's own views must remain safe.
    REQUIRE(store.replace(store.a2(), store.d2(), store.d2Key()).has_value());
    REQUIRE(std::ranges::equal(store.a2(), a2));
    store.clear();
    REQUIRE_FALSE(store.hasCredentials());
    REQUIRE(store.a2().empty());
    REQUIRE(store.d2().empty());
    REQUIRE(store.d2Key().empty());
}

TEST_CASE("state replacement preserves previous paths and isolates staging files", "[session][files]") {
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() /
        ("deepsuki-state-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    REQUIRE(fs::create_directory(dir));
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); }
    } cleanup{dir};

    session::KeystoreSnapshot fixture;
    fixture.uin = 1;
    fixture.uid = "synthetic";
    fixture.a2 = {1};
    fixture.d2 = {2};
    const auto dest = dir / "state.json";
    const auto stale = dir / "state.json.tmp";
    std::ofstream(stale) << "unchanged";
    REQUIRE(session::saveKeystoreFile(dest.string(), fixture).has_value());
    fixture.deviceName = "updated";
    REQUIRE(session::saveKeystoreFile(dest.string(), fixture).has_value());
    const auto saved = session::loadKeystoreFile(dest.string());
    REQUIRE(saved.has_value());
    CHECK(saved->deviceName == "updated");
    std::string marker;
    std::ifstream(stale) >> marker;
    CHECK(marker == "unchanged");
#ifndef _WIN32
    CHECK((fs::status(dest).permissions() & (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
#endif

    // The previous implementation deleted the target on any rename failure,
    // including an empty directory. A failed save must preserve it.
    const auto blocked = dir / "existing-directory";
    REQUIRE(fs::create_directory(blocked));
    CHECK_FALSE(session::saveKeystoreFile(blocked.string(), fixture).has_value());
    CHECK(fs::is_directory(blocked));
    CHECK(std::distance(fs::directory_iterator(dir), fs::directory_iterator{}) == 3);
}

TEST_CASE("keystore round-trips tickets without printing them") {
    session::KeystoreSnapshot snap;
    snap.uin = 10001;
    snap.uid = "u_synthetic_10001";
    snap.deviceName = "DeepSuki-QQNT";
    snap.guid.fill(0x11);
    snap.a2 = {1, 2, 3, 4};
    snap.d2 = {5, 6, 7, 8};
    snap.d2Key.fill(0x22);
    const auto path = (std::filesystem::temp_directory_path() / "deepsuki-keystore-test.json").string();
    REQUIRE(session::saveKeystoreFile(path, snap).has_value());
    auto loaded = session::loadKeystoreFile(path);
    REQUIRE(loaded.has_value());
    CHECK(loaded->uin == 10001);
    CHECK(loaded->uid == "u_synthetic_10001");
    CHECK(loaded->a2 == snap.a2);
    CHECK(loaded->d2 == snap.d2);
    CHECK(loaded->d2Key == snap.d2Key);
    CHECK(loaded->canFastLogin());
    std::ifstream in(path);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(text.find("WLoginSigs") != std::string::npos);
    CHECK(text.find("\"Uin\": 10001") != std::string::npos);
    in.close();
    std::error_code removeError;
    std::filesystem::remove(path, removeError);
    CHECK_FALSE(removeError);
}
