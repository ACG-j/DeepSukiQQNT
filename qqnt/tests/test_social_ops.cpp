
#include <catch2/catch_test_macros.hpp>

#include <string>

import deepsuki.qqnt.protocol.social_ops;
import deepsuki.qqnt.protocol.rich_media;
import deepsuki.qqnt.protocol.oidb;

using namespace deepsuki::qqnt;

TEST_CASE("social and rkey oidb commands match the verified service ids") {
    auto admin = protocol::decodeOidb(protocol::buildSetGroupAdminOidb(10001, "u_test", true));
    REQUIRE(admin.has_value());
    CHECK(admin->command == 0x1096);
    CHECK(admin->service == 1);

    auto removed = protocol::decodeOidb(protocol::buildDeleteFriendOidb("u_test", true));
    REQUIRE(removed.has_value());
    CHECK(removed->command == 0x126b);
    CHECK(removed->service == 0);

    auto request = protocol::decodeOidb(protocol::buildSetFriendRequestOidb("u_test", false));
    REQUIRE(request.has_value());
    CHECK(request->command == 0xb5d);
    CHECK(request->service == 44);

    auto like = protocol::decodeOidb(protocol::buildFriendLikeOidb("u_test", 3));
    REQUIRE(like.has_value());
    CHECK(like->command == 0x7e5);
    CHECK(like->service == 104);

    protocol::RecallNudgeRequest nudge;
    CHECK_FALSE(protocol::buildRecallNudgeOidb(nudge).has_value());
    nudge.group = true;
    nudge.peerUin = 7;
    nudge.sequence = 9;
    nudge.messageUid = 42;
    auto recall = protocol::buildRecallNudgeOidb(nudge);
    REQUIRE(recall.has_value());
    auto recallOidb = protocol::decodeOidb(*recall);
    REQUIRE(recallOidb.has_value());
    CHECK(recallOidb->command == 0xf51);
    CHECK(recallOidb->service == 1);

    const auto imageUrl = protocol::ntImageDownloadUrl("EhQAfile", "CAQSK-key", false);
    CHECK(imageUrl.find("appid=1406") != std::string::npos);
    CHECK(imageUrl.find("fileid=EhQAfile") != std::string::npos);
    CHECK(imageUrl.find("rkey=CAQSK-key") != std::string::npos);
    CHECK(protocol::ntImageDownloadUrl("EhQAfile", "", true).empty());
    CHECK(protocol::ntImageDownloadUrl("", "rkey", true).empty());

    auto rkey = protocol::decodeOidb(protocol::buildFetchRKeyOidb());
    REQUIRE(rkey.has_value());
    CHECK(rkey->command == 0x9067);
    CHECK(rkey->service == 202);

    auto ocr = protocol::decodeOidb(protocol::buildImageOcrOidb("https://example.test/ocr"));
    REQUIRE(ocr.has_value());
    CHECK(ocr->command == 0xe07);
    CHECK(ocr->service == 0);

    auto longNick = protocol::decodeOidb(protocol::buildSetSelfLongNickOidb(123456, "hello"));
    REQUIRE(longNick.has_value());
    CHECK(longNick->command == 0x112a);
    CHECK(longNick->service == 2);
    CHECK(longNick->body.size() > 6);

    auto clearedNick = protocol::decodeOidb(protocol::buildSetSelfLongNickOidb(123456, ""));
    REQUIRE(clearedNick.has_value());
    CHECK(clearedNick->command == 0x112a);
    CHECK(clearedNick->service == 2);
    CHECK(clearedNick->body.size() < longNick->body.size());
}
