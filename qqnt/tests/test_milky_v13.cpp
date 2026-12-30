#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

import deepsuki.qqnt.milky.api_router;
import deepsuki.qqnt.milky.protocol_adapter;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import nlohmann.json;

using namespace deepsuki::qqnt;

namespace {

nlohmann::json callApi(
    const std::shared_ptr<milky::detail::ApiContext>& ctx,
    const std::string& name,
    const nlohmann::json& req) {
    nlohmann::json out;
    milky::detail::dispatchApi(ctx, name, req, [&](nlohmann::json resp) { out = std::move(resp); });
    return out;
}

} // namespace

TEST_CASE("Milky v1.3 parses outgoing rich media and forward segments", "[milky_v13]") {
    const nlohmann::json arr = {
        {{"type", "image"}, {"data", {{"uri", "file:///a.png"}, {"sub_type", "sticker"}, {"summary", "[hi]"}}}},
        {{"type", "record"}, {"data", {{"uri", "file:///v.silk"}}}},
        {{"type", "video"}, {"data", {{"uri", "file:///c.mp4"}, {"thumb_uri", "file:///t.jpg"}}}},
        {{"type", "forward"}, {"data", {
            {"title", "Chat"},
            {"summary", "1 msg"},
            {"messages", {{
                {"user_id", 10001},
                {"sender_name", "Alice"},
                {"time", 1700000000},
                {"segments", {{{"type", "text"}, {"data", {{"text", "nested"}}}}}},
            }}},
        }}},
    };
    auto parsed = milky::detail::parseMilkyOutgoingSegments(arr);
    REQUIRE(parsed.has_value());
    REQUIRE(parsed->size() == 4);

    CHECK((*parsed)[0].kind == protocol::SegmentKind::Image);
    CHECK((*parsed)[0].fileId == "file:///a.png");
    CHECK((*parsed)[0].subType == 1);
    CHECK((*parsed)[0].summary == "[hi]");

    CHECK((*parsed)[1].kind == protocol::SegmentKind::Record);
    CHECK((*parsed)[1].fileId == "file:///v.silk");

    CHECK((*parsed)[2].kind == protocol::SegmentKind::Video);
    CHECK((*parsed)[2].fileId == "file:///c.mp4");
    CHECK((*parsed)[2].coverRef == "file:///t.jpg");

    CHECK((*parsed)[3].kind == protocol::SegmentKind::Forward);
    CHECK((*parsed)[3].summary == "Chat");
    CHECK((*parsed)[3].text == "1 msg");
    REQUIRE((*parsed)[3].forwardNodes.size() == 1);
    CHECK((*parsed)[3].forwardNodes[0].uin == 10001);
    CHECK((*parsed)[3].forwardNodes[0].name == "Alice");
    CHECK((*parsed)[3].forwardNodes[0].time == 1700000000);
    REQUIRE((*parsed)[3].forwardNodes[0].content.size() == 1);
    CHECK((*parsed)[3].forwardNodes[0].content[0].text == "nested");

    CHECK_FALSE(milky::detail::parseMilkyOutgoingSegments({{{"type", "image"}, {"data", nlohmann::json::object()}}}).has_value());
    CHECK_FALSE(milky::detail::parseMilkyOutgoingSegments({{{"type", "record"}, {"data", nlohmann::json::object()}}}).has_value());
    CHECK_FALSE(milky::detail::parseMilkyOutgoingSegments({{{"type", "video"}, {"data", nlohmann::json::object()}}}).has_value());
    CHECK_FALSE(milky::detail::parseMilkyOutgoingSegments({{{"type", "forward"}, {"data", nlohmann::json::object()}}}).has_value());
}

TEST_CASE("Milky v1.3 encodes incoming File, Forward, and MarketFace segments", "[milky_v13]") {
    protocol::MessageSegment file;
    file.kind = protocol::SegmentKind::File;
    file.fileId = "fid-1";
    file.fileName = "doc.pdf";
    file.fileSize = 4096;
    file.fileHash = "deadbeef";

    protocol::MessageSegment fwd;
    fwd.kind = protocol::SegmentKind::Forward;
    fwd.fileId = "res-1";
    fwd.summary = "Title";
    fwd.text = "View 1";
    protocol::ForwardNode node;
    node.name = "Bob";
    node.content.push_back(protocol::MessageSegment::makeText("hello"));
    fwd.forwardNodes.push_back(std::move(node));

    protocol::MessageSegment mf;
    mf.kind = protocol::SegmentKind::MarketFace;
    mf.packageId = 42;
    mf.fileId = "emoji-id";
    mf.key = "emoji-key";
    mf.summary = "[smile]";
    mf.url = "https://example.invalid/mf.png";

    const auto out = milky::detail::toMilkySegments({file, fwd, mf});
    REQUIRE(out.size() == 3);
    CHECK(out[0]["type"] == "file");
    CHECK(out[0]["data"]["file_id"] == "fid-1");
    CHECK(out[0]["data"]["file_name"] == "doc.pdf");
    CHECK(out[0]["data"]["file_size"] == 4096);
    CHECK(out[0]["data"]["file_hash"] == "deadbeef");

    CHECK(out[1]["type"] == "forward");
    CHECK(out[1]["data"]["forward_id"] == "res-1");
    CHECK(out[1]["data"]["title"] == "Title");
    CHECK(out[1]["data"]["summary"] == "View 1");
    REQUIRE(out[1]["data"]["preview"].size() == 1);
    CHECK(out[1]["data"]["preview"][0] == "Bob: hello");

    CHECK(out[2]["type"] == "market_face");
    CHECK(out[2]["data"]["emoji_package_id"] == 42);
    CHECK(out[2]["data"]["emoji_id"] == "emoji-id");
    CHECK(out[2]["data"]["key"] == "emoji-key");
    CHECK(out[2]["data"]["summary"] == "[smile]");
    CHECK(out[2]["data"]["url"] == "https://example.invalid/mf.png");
}

TEST_CASE("Milky v1.3 file APIs validate parameters and session state", "[milky_v13]") {
    auto bot = std::make_shared<runtime::BotClient>(nullptr);
    auto ctx = std::make_shared<milky::detail::ApiContext>(bot);

    CHECK(callApi(ctx, "upload_private_file", {})["retcode"] == -400);
    CHECK(callApi(ctx, "upload_private_file", {{"user_id", 1}, {"file_uri", "/a"}, {"file_name", "a"}})["retcode"] == -500);
    CHECK(callApi(ctx, "upload_group_file", {})["retcode"] == -400);
    CHECK(callApi(ctx, "upload_group_file", {{"group_id", 1}, {"file_uri", "/a"}, {"file_name", "a"}})["retcode"] == -500);
    CHECK(callApi(ctx, "get_private_file_download_url", {})["retcode"] == -400);
    CHECK(callApi(ctx, "get_private_file_download_url", {{"user_id", 1}, {"file_id", "f"}})["retcode"] == -500);
    CHECK(callApi(ctx, "get_group_file_download_url", {})["retcode"] == -400);
    CHECK(callApi(ctx, "get_group_file_download_url", {{"group_id", 1}, {"file_id", "f"}})["retcode"] == -500);
    CHECK(callApi(ctx, "get_group_files", {})["retcode"] == -400);
    CHECK(callApi(ctx, "get_group_files", {{"group_id", 1}})["retcode"] == -500);
    CHECK(callApi(ctx, "move_group_file", {})["retcode"] == -400);
    CHECK(callApi(ctx, "rename_group_file", {})["retcode"] == -400);
    CHECK(callApi(ctx, "delete_group_file", {})["retcode"] == -400);
    CHECK(callApi(ctx, "persist_group_file", {})["retcode"] == -400);
    CHECK(callApi(ctx, "create_group_folder", {})["retcode"] == -400);
    CHECK(callApi(ctx, "rename_group_folder", {})["retcode"] == -400);
    CHECK(callApi(ctx, "delete_group_folder", {})["retcode"] == -400);
}

TEST_CASE("Milky v1.3 message, friend, and group APIs validate and read store", "[milky_v13]") {
    auto bot = std::make_shared<runtime::BotClient>(nullptr);
    protocol::BotMessage stored;
    stored.chatType = protocol::ChatType::Group;
    stored.peerUin = 555;
    stored.senderUin = 777;
    stored.sequence = 42;
    stored.timestamp = 1700000123;
    stored.segments.push_back(protocol::MessageSegment::makeText("cached"));
    bot->messageStore().record(stored);

    auto ctx = std::make_shared<milky::detail::ApiContext>(bot);

    const auto hit = callApi(ctx, "get_message", {{"message_scene", "group"}, {"peer_id", 555}, {"message_seq", 42}});
    CHECK(hit["retcode"] == 0);
    CHECK(hit["data"]["message"]["sender_id"] == 777);
    CHECK(hit["data"]["message"]["segments"][0]["data"]["text"] == "cached");

    CHECK(callApi(ctx, "get_message", {{"message_scene", "group"}, {"peer_id", 555}, {"message_seq", 99}})["retcode"] == 404);
    CHECK(callApi(ctx, "get_message", {{"message_scene", "bad"}, {"peer_id", 555}, {"message_seq", 42}})["retcode"] == -400);
    CHECK(callApi(ctx, "recall_private_message", {})["retcode"] == -400);
    CHECK(callApi(ctx, "get_resource_temp_url", {})["retcode"] == -400);
    CHECK(callApi(ctx, "get_resource_temp_url", {{"resource_id", "missing"}})["retcode"] == 404);
    CHECK(callApi(ctx, "get_forwarded_messages", {})["retcode"] == -400);
    CHECK(callApi(ctx, "get_forwarded_messages", {{"forward_id", "res"}})["retcode"] == -500);
    CHECK(callApi(ctx, "get_history_messages", {{"message_scene", "friend"}, {"peer_id", 123}})["retcode"] == -400);
    CHECK(callApi(ctx, "accept_friend_request", {})["retcode"] == -400);
    CHECK(callApi(ctx, "reject_friend_request", {})["retcode"] == -400);
    CHECK(callApi(ctx, "send_profile_like", {})["retcode"] == -400);
    CHECK(callApi(ctx, "set_group_member_admin", {{"group_id", 1}})["retcode"] == -400);
}
