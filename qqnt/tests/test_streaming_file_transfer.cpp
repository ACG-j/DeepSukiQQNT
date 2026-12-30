#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <string>
#include <vector>

import nlohmann.json;
import mcpplibs.mwrap.trantor;

import deepsuki.qqnt.crypto.hash;
import deepsuki.qqnt.highway.frame;
import deepsuki.qqnt.highway.uploader;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.resource_loader;
import deepsuki.qqnt.onebot11.action_file_download;
import deepsuki.qqnt.protocol.push_events;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_enrichment;
import deepsuki.qqnt.runtime.message_id_store;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

TEST_CASE("Disk-backed UploadFrameStream matches in-memory buildUploadFrames and fails fast on truncation", "[file-stream]") {
    const auto dir = std::filesystem::temp_directory_path();
    const auto filePath = dir / "deepsuki-disk-stream-fixture.bin";
    const std::vector<std::uint8_t> content{'A', 'B', 'C', 'D', 'E', 'F', 'G'};
    {
        std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(content.data()), static_cast<std::streamsize>(content.size()));
    }

    const std::vector<std::uint8_t> ticket{1, 2, 3};
    const std::vector<std::uint8_t> ext{7, 8};
    const std::vector<std::uint8_t> sig{9, 10};
    const auto md5 = crypto::md5(content);

    const auto expected = highway::buildUploadFrames("10001", 1600001604, 71, ticket, ext, sig, content, 3);
    highway::UploadFrameStream diskStream(
        "10001", 1600001604, 71, ticket, ext, sig, filePath, content.size(), md5, 3);
    REQUIRE(diskStream.frameCount() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(diskStream.buildFrame(i) == expected[i]);
    }
    CHECK(diskStream.buildFrame(expected.size()).empty());

    // Empty 0-byte disk file still emits one valid 0-payload Highway frame.
    const auto emptyPath = dir / "deepsuki-disk-stream-empty.bin";
    { std::ofstream out(emptyPath, std::ios::binary | std::ios::trunc); }
    const auto emptyMd5 = crypto::md5({});
    const auto expectedEmpty = highway::buildUploadFrames("10001", 1600001604, 71, ticket, ext, sig, {}, 3);
    highway::UploadFrameStream emptyDisk(
        "10001", 1600001604, 71, ticket, ext, sig, emptyPath, 0, emptyMd5, 3);
    REQUIRE(emptyDisk.frameCount() == 1);
    CHECK(emptyDisk.buildFrame(0) == expectedEmpty[0]);
    std::filesystem::remove(emptyPath);

    // Truncating/removing the file mid-upload makes frameProvider return empty,
    // and uploadHighwayStream must fail fast instead of posting a 0-byte body.
    std::filesystem::remove(filePath);
    CHECK(diskStream.buildFrame(0).empty());

    trantor::EventLoopThread loopThread;
    loopThread.run();
    auto promise = std::make_shared<std::promise<std::expected<void, std::string>>>();
    auto future = promise->get_future();
    highway::uploadHighwayStream(
        loopThread.getLoop(),
        net::ParsedEndpointUrl{"http", "127.0.0.1", 9, "/cgi-bin/httpconn"},
        diskStream.frameCount(),
        [&diskStream](std::size_t idx) { return diskStream.buildFrame(idx); },
        [promise](auto res) { promise->set_value(std::move(res)); });
    REQUIRE(future.wait_for(5s) == std::future_status::ready);
    const auto failed = future.get();
    REQUIRE_FALSE(failed.has_value());
    CHECK(failed.error() == "Highway frame read failed");
}

TEST_CASE("resolveLocalResourceFile and hashResourceFile stream hashes off the event loop", "[file-stream]") {
    CHECK_FALSE(net::resolveLocalResourceFile("https://example.com/a.bin")->has_value());
    CHECK_FALSE(net::resolveLocalResourceFile("base64://TQ==")->has_value());

    const auto blocked = net::resolveLocalResourceFile("/tmp/keystore.json");
    REQUIRE_FALSE(blocked.has_value());
    CHECK(blocked.error() == "local resource path is not allowed");

    const auto dir = std::filesystem::temp_directory_path();
    const auto path = dir / "deepsuki-hash-pool-test.bin";
    std::vector<std::uint8_t> payload(8192);
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = static_cast<std::uint8_t>((i * 31U + 7U) & 0xffU);
    }
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
    }

    const auto resolved = net::resolveLocalResourceFile(path.string());
    REQUIRE(resolved.has_value());
    REQUIRE(resolved->has_value());
    CHECK(**resolved == path);

    trantor::EventLoopThread loopThread;
    loopThread.run();
    auto promise = std::make_shared<std::promise<net::FileHashResult>>();
    auto future = promise->get_future();
    net::hashResourceFile(loopThread.getLoop(), path, [promise](auto res) {
        promise->set_value(std::move(res));
    });
    REQUIRE(future.wait_for(5s) == std::future_status::ready);
    const auto hashed = future.get();
    std::filesystem::remove(path);

    REQUIRE(hashed.has_value());
    CHECK(hashed->size == payload.size());
    CHECK(hashed->md5 == crypto::md5(payload));
    CHECK(hashed->sha1 == crypto::sha1(payload));
    CHECK(hashed->triSha1 == crypto::triSha1(payload));
}

TEST_CASE("Download filename derivation extracts Content-Disposition and ftn_handler fname", "[file-stream]") {
    CHECK(onebot11::extractContentDispositionFilename(
              "attachment; filename=\"fallback.pdf\"; filename*=UTF-8''%E6%B5%8B%E8%AF%95%20doc.pdf") ==
          "测试 doc.pdf");
    CHECK(onebot11::extractContentDispositionFilename("attachment; filename=\"../../etc/report.zip\"") ==
          "report.zip");
    CHECK(onebot11::deriveDownloadFilename(
              "https://dl.qq.com/ftn_handler/AB12/?fname=%E7%AC%94%E8%AE%B0+v2.pdf") ==
          "笔记+v2.pdf");
    CHECK(onebot11::deriveDownloadFilename(
              "https://cdn.example.com/blob/opaque-id",
              "attachment; filename=\"slides.pptx\"") ==
          "slides.pptx");
}

TEST_CASE("enrichEvent resolves UINs for GroupMuteNotice and GroupAdminNotice", "[file-stream]") {
    runtime::ContactCache contacts;
    runtime::MessageIdStore store;
    contacts.learnIdentity(10001, "u_op");
    contacts.learnIdentity(20002, "u_target");

    protocol::PushEvent muteEv = protocol::GroupMuteNotice{
        .groupUin = 90001,
        .operatorUin = 0,
        .operatorUid = "u_op",
        .targetUin = 0,
        .targetUid = "u_target",
        .duration = 600,
    };
    runtime::detail::enrichEvent(contacts, store, muteEv);
    const auto& mute = std::get<protocol::GroupMuteNotice>(muteEv);
    CHECK(mute.operatorUin == 10001);
    CHECK(mute.targetUin == 20002);

    protocol::PushEvent adminEv = protocol::GroupAdminNotice{
        .groupUin = 90001,
        .targetUin = 0,
        .targetUid = "u_target",
        .isSet = true,
    };
    runtime::detail::enrichEvent(contacts, store, adminEv);
    const auto& admin = std::get<protocol::GroupAdminNotice>(adminEv);
    CHECK(admin.targetUin == 20002);
}
