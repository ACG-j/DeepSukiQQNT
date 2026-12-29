#include <catch2/catch_test_macros.hpp>

#include "wtlogin_hex_fixture.hpp"

import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.protocol.group_fs;
import deepsuki.qqnt.protocol.group_at_all_quota;
import deepsuki.qqnt.protocol.oidb;

using deepsuki::qqnt::codec::ProtoWriter;
using namespace deepsuki::qqnt::protocol;
using deepsuki::qqnt::wtlogin_fixture::fromHex;

TEST_CASE("Group FS listing preserves root defaults and typed entries", "[fs_split]") {
    CHECK(buildGroupFileListOidb(300, "", 5, 0) == fromHex("08d80d10012213121108ac0210071a012f2832480168058801026001"));
    // The middle item has an unknown type and must not show up in either collection.
    const auto listing = parseGroupFileListOidb(fromHex(
        "08d80d1001223f123d20002a1f08011a1b0a0146120141188180808010206630044005480678ac0282010144"
        "2a0208072a14080212100a014412012f1a014220072808309003"));
    REQUIRE(listing.has_value());
    CHECK_FALSE(listing->end);
    REQUIRE(listing->files.size() == 1);
    REQUIRE(listing->folders.size() == 1);
    const auto& file = listing->files[0];
    CHECK_FALSE(file.folder);
    CHECK(file.id == "F");
    CHECK(file.name == "A");
    CHECK(file.parentId == "D");
    CHECK(file.size == 0x100000001ULL);
    CHECK(file.busId == 102);
    CHECK(file.uploadTime == 4);
    CHECK(file.modifyTime == 5);
    CHECK(file.downloadTimes == 6);
    CHECK(file.uploaderUin == 300);
    const auto& folder = listing->folders[0];
    CHECK(folder.folder);
    CHECK(folder.id == "D");
    CHECK(folder.name == "B");
    CHECK(folder.parentId == "/");
    CHECK(folder.uploadTime == 7);
    CHECK(folder.modifyTime == 8);
    CHECK(folder.uploaderUin == 400);
}

TEST_CASE("Group FS tickets distinguish transfer key fields and download host priority", "[fs_split]") {
    CHECK(buildGroupFileUploadOidb(300, "", "x", 128, fromHex("11"), fromHex("22"), fromHex("33")) ==
          fromHex("08d60d100022210a1f08ac021007186620062a012f3201783a022f784080014a01115201225a0133"));
    const auto upload = parseGroupFileUploadOidb(fromHex("08d60d100022160a14220269703a026964420200ff4a0101500170903f"));
    REQUIRE(upload.has_value());
    CHECK(upload->exists);
    CHECK(upload->fileId == "id");
    CHECK(upload->fileKey == fromHex("00ff"));
    CHECK(upload->checkKey == fromHex("01"));
    CHECK(upload->uploadIp == "ip");
    CHECK(upload->uploadPort == 8080);

    const auto secure = parseGroupFileDownloadOidb(fromHex("08d60d100222161a142a05706c61696e32030abc006a06736563757265"), "a b");
    REQUIRE(secure.has_value());
    CHECK(*secure == "https://secure/ftn_handler/0ABC00/?fname=a%20b");
    const auto special = parseGroupFileDownloadOidb(
        fromHex("08d60d100222161a142a05706c61696e32030abc006a06736563757265"), "中文&a+b#1.pdf");
    REQUIRE(special.has_value());
    CHECK(*special == "https://secure/ftn_handler/0ABC00/?fname=%E4%B8%AD%E6%96%87%26a%2Bb%231.pdf");
    const auto fallback = parseGroupFileDownloadOidb(fromHex("08d60d1002220e1a0c2a05706c61696e32030abc00"), "x");
    REQUIRE(fallback.has_value());
    CHECK(*fallback == "https://plain/ftn_handler/0ABC00/?fname=x");
    const auto missing = parseGroupFileDownloadOidb(fromHex("08d60d100222091a072a05706c61696e"), "x");
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error() == "group file download response has no URL");
}

TEST_CASE("Group FS mutations preserve field selection and signed acknowledgement errors", "[fs_split]") {
    CHECK(buildGroupFileMoveOidb(300, "x", "p", "q") == fromHex("08d60d10052212321008ac02100718662201782a0170320171"));
    CHECK(buildGroupFolderCreateOidb(300, "", "x") == fromHex("08d70d1000220d0a0b08ac0210071a012f220178"));
    CHECK(buildGroupFileFeedOidb(300, "x", 129) == fromHex("08d90d100422132a1108ac0210021a0a08661201781881012801"));

    const auto payload = fromHex("08d70d1002221a1207080312036f6c641a0f08fdffffffffffffffff0112026e6f");
    const auto rename = parseGroupFsAck(payload, 3, "rename");
    REQUIRE_FALSE(rename.has_value());
    CHECK(rename.error() == "rename rejected (-3): no");
    const auto other = parseGroupFsAck(payload, 2, "other");
    REQUIRE_FALSE(other.has_value());
    CHECK(other.error() == "other rejected (3): old");
    CHECK(parseGroupFsAck(payload, 4, "missing").has_value());
    const auto download = parseGroupFileDownloadOidb(fromHex("08d60d100222111a0f08fdffffffffffffffff0112026e6f"), "x");
    REQUIRE_FALSE(download.has_value());
    CHECK(download.error() == "group file download rejected (-3): no");
}

TEST_CASE("Group FS quotas preserve full flags, 64-bit counters and error layers", "[fs_split]") {
    const auto count = parseGroupFileCountOidb(fromHex("08d80d100222081a062009300a3801"));
    REQUIRE(count.has_value());
    CHECK(count->fileCount == 9);
    CHECK(count->limitCount == 10);
    CHECK(count->full);
    const auto space = parseGroupFileSpaceOidb(fromHex("08d80d1003220e220c208180808020288380808010"));
    REQUIRE(space.has_value());
    CHECK(space->totalSpace == 0x200000001ULL);
    CHECK(space->usedSpace == 0x100000003ULL);

    const auto inner = parseGroupFileCountOidb(fromHex("08d80d1002220b1a090808120571756f7461"));
    REQUIRE_FALSE(inner.has_value());
    CHECK(inner.error() == "quota");
    const auto outer = parseGroupFileCountOidb(fromHex("08d80d100218092a056f75746572"));
    REQUIRE_FALSE(outer.has_value());
    CHECK(outer.error() == "OidbSvcTrpcTcp.0x6d8_2 failed with result 9: outer");
    const auto malformed = parseGroupFileCountOidb(fromHex("220202"));
    REQUIRE_FALSE(malformed.has_value());
    CHECK(malformed.error() == "oidb: bad body");
}

TEST_CASE("Offline FS upload and private file message have different envelopes", "[fs_split]") {
    CHECK(buildOfflineFileUploadOidb("s", "r", "x", 128, fromHex("11"), fromHex("22"),
                                     fromHex("33"), fromHex("44")) == fromHex(
        "08b71c10a40d223508a40d10009a0124520173a2010172f0018001c202017892030122e2030133"
        "b204022f78f2060111c2070144a80603b00601c00c01"));
    const auto ticket = parseOfflineFileUploadOidb(fromHex("08b71c10a40d221a9a0117e203026970d205026964a2060180f00601c20c03637263"));
    REQUIRE(ticket.has_value());
    CHECK(ticket->exists);
    CHECK(ticket->uuid == "id");
    CHECK(ticket->uploadKey == fromHex("80"));
    CHECK(ticket->crcMedia == "crc");
    REQUIRE(ticket->uploadUrls.size() == 1);
    CHECK(ticket->uploadUrls[0] == "http://ip:80/");
    const auto rejected = parseOfflineFileUploadOidb(fromHex("08b71c10a40d220a9a01075004a201026e6f"));
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error() == "offline file upload rejected (4): no");

    CHECK(buildPrivateFileMessage(300, "r", "x", "id", "crc", fromHex("22"), 128, 7, 9, 300) == fromHex(
        "0a0a7a0808ac021004420172120808011000180020001a2212200a1e08001a0269642201222a0178"
        "3080014801900300b803ac02ca030363726320072809"));
}

TEST_CASE("FS Highway upload extension distinguishes group routing from private", "[fs_split]") {
    CHECK(buildFileUploadExt(3, 300, "x", 128, fromHex("11"), fromHex("22"), fromHex("33"),
                             fromHex("44"), "id", fromHex("55"), "ip", 80, true) == fromHex(
        "08641001a20661a2060d0866a00603c00cac028019ac02c20c1da0068001c20c0111e212012282190133a21f0144"
        "c225026964e22b0155e21217a00603c20c03313030e01203821905312e312e31c02504821904a2060178"
        "a21f0dc20c0a0a060801120269701050"));
    CHECK(buildFileUploadExt(3, 300, "x", 128, fromHex("11"), fromHex("22"), fromHex("33"),
                             fromHex("44"), "id", fromHex("55"), "ip", 80, true, 105) == fromHex(
        "08641001a20661a2060d0869a00603c00cac028019ac02c20c1da0068001c20c0111e212012282190133a21f0144"
        "c225026964e22b0155e21217a00603c20c03313030e01203821905312e312e31c02504821904a2060178"
        "a21f0dc20c0a0a060801120269701050"));
    CHECK(buildFileUploadExt(3, 300, "x", 128, fromHex("11"), fromHex("22"), fromHex("33"),
                             fromHex("44"), "id", fromHex("55"), "ip", 80, false) == fromHex(
        "08641001a20657a20603a00603c20c1da0068001c20c0111e212012282190133a21f0144c225026964e22b0155"
        "e21217a00603c20c03313030e01203821905312e312e31c02504821904a2060178a21f0dc20c0a0a060801"
        "120269701050c00c01"));
    CHECK(buildGroupFileDownloadOidb(300, "x", 105) != buildGroupFileDownloadOidb(300, "x", 102));
    CHECK(buildGroupFileDeleteOidb(300, "x", 105) != buildGroupFileDeleteOidb(300, "x", 102));
    CHECK(buildGroupFileMoveOidb(300, "x", "p", "q", 105) != buildGroupFileMoveOidb(300, "x", "p", "q", 102));
    CHECK(buildGroupFileFeedOidb(300, "x", 129, 105) != buildGroupFileFeedOidb(300, "x", 129, 102));
}

TEST_CASE("Group mention quota in the FS interface keeps account and group counters separate", "[fs_split]") {
    CHECK(buildGroupAtAllRemainOidb(300, 400) == fromHex("08a7111000220c08011002180120ac02289003"));
    const auto quota = parseGroupAtAllRemainOidb(fromHex("08a71110002206080110031805"));
    REQUIRE(quota.has_value());
    CHECK(quota->canAtAll);
    CHECK(quota->remainForUin == 3);
    CHECK(quota->remainForGroup == 5);
}

TEST_CASE("Offline FS download (0xe37_1200) parses both ftn_handler and direct URL replies", "[fs_split]") {
    const auto req = buildOfflineFileDownloadOidb("u_self", "uuid-1", "hash-1");
    const auto decoded = decodeOidb(req);
    REQUIRE(decoded.has_value());
    CHECK(decoded->command == 0xe37);
    CHECK(decoded->service == 1200);

    // Format 1: extra.download (field 120 -> 102 -> 8 bytes, 11 dns) + metadata (field 40 -> 4 size, 7 name)
    auto buildReply = [](auto&& fillResult) {
        ProtoWriter dlMeta;
        dlMeta.varintField(4, 2048);
        dlMeta.stringField(7, "notes.pdf");
        ProtoWriter res;
        fillResult(res);
        ProtoWriter inner;
        inner.varintField(10, 0);
        inner.bytesField(30, res.data());
        inner.bytesField(40, dlMeta.data());
        ProtoWriter body;
        body.bytesField(14, inner.data());
        return encodeOidb(0xe37, 1200, body.data());
    };

    const auto ftn = parseOfflineFileDownloadOidb(buildReply([](ProtoWriter& res) {
        ProtoWriter dl;
        dl.bytesField(8, fromHex("ab12"));
        dl.stringField(11, "dl.qq.com");
        ProtoWriter extra;
        extra.bytesField(102, dl.data());
        res.bytesField(120, extra.data());
    }));
    REQUIRE(ftn.has_value());
    CHECK(ftn->url == "https://dl.qq.com/ftn_handler/AB12/?fname=notes.pdf");
    CHECK(ftn->fileName == "notes.pdf");
    CHECK(ftn->fileSize == 0);

    // Format 2: direct server (20) / port (40) / url (50)
    const auto direct = parseOfflineFileDownloadOidb(buildReply([](ProtoWriter& res) {
        res.stringField(20, "1.2.3.4");
        res.varintField(40, 8080);
        res.stringField(50, "/ftn?a=1");
    }));
    REQUIRE(direct.has_value());
    CHECK(direct->url == "http://1.2.3.4:8080/ftn?a=1&isthumb=0");

    // Offline ftn_handler URL also percent-encodes file name query values
    const auto ftnEncoded = parseOfflineFileDownloadOidb(buildReply([](ProtoWriter& res) {
        ProtoWriter dl;
        dl.bytesField(8, fromHex("ab12"));
        dl.stringField(11, "dl.qq.com");
        ProtoWriter extra;
        extra.bytesField(102, dl.data());
        res.bytesField(120, extra.data());
    }), "unused");
    REQUIRE(ftnEncoded.has_value());
    CHECK(ftnEncoded->url == "https://dl.qq.com/ftn_handler/AB12/?fname=notes.pdf");

    // Rejected reply
    ProtoWriter errInner;
    errInner.varintField(10, 42);
    errInner.stringField(20, "expired");
    ProtoWriter errBody;
    errBody.bytesField(14, errInner.data());
    const auto rejected = parseOfflineFileDownloadOidb(encodeOidb(0xe37, 1200, errBody.data()));
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error() == "offline file download rejected (42): expired");
}

TEST_CASE("Offline FS upload prefers media platform key/hosts and builds finalize metadata", "[fs_split]") {
    ProtoWriter addr;
    addr.varintField(3, 0x04030201U);  // 1.2.3.4 in little-endian octet order
    addr.varintField(4, 8080);

    ProtoWriter upload;
    upload.varintField(10, 0);
    upload.stringField(60, "legacy-ip");
    upload.stringField(70, "upload.example");
    upload.varintField(80, 9000);
    upload.stringField(90, "uuid-mp");
    upload.bytesField(100, fromHex("11"));
    upload.stringField(130, "list-ip");
    upload.stringField(200, "crc-mp");
    upload.bytesField(210, addr.data());
    upload.bytesField(220, fromHex("aa22"));

    ProtoWriter body;
    body.bytesField(19, upload.data());
    const auto ticket = parseOfflineFileUploadOidb(encodeOidb(0xe37, 1700, body.data()));
    REQUIRE(ticket.has_value());
    CHECK(ticket->uuid == "uuid-mp");
    CHECK(ticket->crcMedia == "crc-mp");
    CHECK(ticket->uploadKey == fromHex("aa22"));
    REQUIRE(ticket->uploadUrls.size() == 4);
    CHECK(ticket->uploadUrls[0] == "http://1.2.3.4:8080/");
    CHECK(ticket->uploadUrls[1] == "http://legacy-ip:9000/");
    CHECK(ticket->uploadUrls[2] == "http://list-ip:9000/");
    CHECK(ticket->uploadUrls[3] == "http://upload.example:9000/");

    const auto finReq = buildOfflineFileFinalizeOidb("u_s", "u_r", "uuid-mp", "crc-mp");
    const auto decodedFin = decodeOidb(finReq);
    REQUIRE(decodedFin.has_value());
    CHECK(decodedFin->command == 0xe37);
    CHECK(decodedFin->service == 800);

    ProtoWriter finMeta;
    finMeta.varintField(3, 11);
    finMeta.bytesField(100, fromHex("de"));
    finMeta.bytesField(101, fromHex("ad"));
    finMeta.varintField(110, 2);
    finMeta.varintField(130, 1700000000);
    ProtoWriter finInner;
    finInner.varintField(10, 0);
    finInner.bytesField(30, finMeta.data());
    ProtoWriter finBody;
    finBody.bytesField(10, finInner.data());
    const auto parsedFin = parseOfflineFileFinalizeOidb(encodeOidb(0xe37, 800, finBody.data()));
    REQUIRE(parsedFin.has_value());
    CHECK(parsedFin->field3 == 11);
    CHECK(parsedFin->field100 == fromHex("de"));
    CHECK(parsedFin->field101 == fromHex("ad"));
    CHECK(parsedFin->field110 == 2);
    CHECK(parsedFin->timestamp1 == 1700000000);

    const auto msgWithFin = buildPrivateFileMessage(
        300, "u_r", "x", "uuid-mp", "crc-mp", fromHex("22"), 128, 7, 9, 300, "u_s", &*parsedFin);
    const auto msgWithoutFin = buildPrivateFileMessage(
        300, "u_r", "x", "uuid-mp", "crc-mp", fromHex("22"), 128, 7, 9, 300);
    CHECK(msgWithFin.size() > msgWithoutFin.size());
}

TEST_CASE("Group FS builds 0x6d6_4 rename and 0x6d9_0 persist OIDB requests", "[fs_split]") {
    const auto renameReq = buildGroupFileRenameOidb(888001, "/file-id-1", "/folder-a", "renamed.pdf", 102);
    const auto renameOidb = decodeOidb(renameReq);
    REQUIRE(renameOidb.has_value());
    CHECK(renameOidb->command == 0x6d6);
    CHECK(renameOidb->service == 4);
    {
        deepsuki::qqnt::codec::ProtoReader outer(renameOidb->body);
        std::uint32_t field = 0, wt = 0;
        std::span<const std::uint8_t> innerBytes;
        while (outer.nextField(field, wt)) {
            if (field == 5 && wt == 2) REQUIRE(outer.readBytes(innerBytes));
            else REQUIRE(outer.skipField(wt));
        }
        REQUIRE_FALSE(outer.failed());
        REQUIRE_FALSE(innerBytes.empty());
        std::uint64_t groupUin = 0, appId = 0, busId = 0;
        std::string fileId, parentFolder, newName;
        deepsuki::qqnt::codec::ProtoReader inner(innerBytes);
        while (inner.nextField(field, wt)) {
            if (field == 1) REQUIRE(inner.readU64(groupUin));
            else if (field == 2) REQUIRE(inner.readU64(appId));
            else if (field == 3) REQUIRE(inner.readU64(busId));
            else if (field == 4) REQUIRE(inner.readString(fileId));
            else if (field == 5) REQUIRE(inner.readString(parentFolder));
            else if (field == 6) REQUIRE(inner.readString(newName));
            else REQUIRE(inner.skipField(wt));
        }
        REQUIRE_FALSE(inner.failed());
        CHECK(groupUin == 888001);
        CHECK(appId == 7);
        CHECK(busId == 102);
        CHECK(fileId == "/file-id-1");
        CHECK(parentFolder == "/folder-a");
        CHECK(newName == "renamed.pdf");
    }

    const auto persistReq = buildGroupFilePersistOidb(888002, "/temp-file-2", 102);
    const auto persistOidb = decodeOidb(persistReq);
    REQUIRE(persistOidb.has_value());
    CHECK(persistOidb->command == 0x6d9);
    CHECK(persistOidb->service == 0);
    {
        deepsuki::qqnt::codec::ProtoReader outer(persistOidb->body);
        std::uint32_t field = 0, wt = 0;
        std::span<const std::uint8_t> innerBytes;
        while (outer.nextField(field, wt)) {
            if (field == 1 && wt == 2) REQUIRE(outer.readBytes(innerBytes));
            else REQUIRE(outer.skipField(wt));
        }
        REQUIRE_FALSE(outer.failed());
        REQUIRE_FALSE(innerBytes.empty());
        std::uint64_t groupUin = 0, busId = 0;
        std::string fileId;
        deepsuki::qqnt::codec::ProtoReader inner(innerBytes);
        while (inner.nextField(field, wt)) {
            if (field == 1) REQUIRE(inner.readU64(groupUin));
            else if (field == 3) REQUIRE(inner.readU64(busId));
            else if (field == 4) REQUIRE(inner.readString(fileId));
            else REQUIRE(inner.skipField(wt));
        }
        REQUIRE_FALSE(inner.failed());
        CHECK(groupUin == 888002);
        CHECK(busId == 102);
        CHECK(fileId == "/temp-file-2");
    }
}
