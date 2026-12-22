#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoop.h>
#include <trantor/net/EventLoopThread.h>

import std;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

namespace {

using Json = nlohmann::json;

class OfflineActions {
public:
    explicit OfflineActions(onebot11::OneBot11Config config = {}) {
        loopThread_.run();
        auto* loop = loopThread_.getLoop();
        // Neither the session nor the OneBot listener is started.
        client_ = std::make_shared<runtime::BotClient>(
            std::make_shared<session::BotSession>(loop, session::BotSessionConfig{}));
        server_ = std::make_shared<onebot11::OneBot11Server>(loop, client_, std::move(config));
    }

    runtime::BotClient& client() { return *client_; }

    Json data(const std::string& action, const Json& params = Json::object()) {
        INFO("OneBot action: " << action);
        const auto response = invoke(action, params);
        REQUIRE(response.at("status") == "ok");
        REQUIRE(response.at("retcode") == 0);
        return response.at("data");
    }

    void fails(const std::string& action, const Json& params, int retcode,
               const std::string& message = {}) {
        INFO("OneBot action: " << action);
        const auto response = invoke(action, params);
        CHECK(response.at("status") == "failed");
        CHECK(response.at("retcode") == retcode);
        CHECK(response.at("data").is_null());
        if (!message.empty()) {
            CHECK(response.at("message") == message);
            CHECK(response.at("wording") == message);
        }
    }

private:
    Json invoke(const std::string& action, const Json& params) {
        auto reply = std::make_shared<std::promise<Json>>();
        auto result = reply->get_future();
        loopThread_.getLoop()->runInLoop([server = server_, action, params, reply] {
            server->invokeAction(action, params, [reply](Json response) {
                reply->set_value(std::move(response));
            });
        });
        REQUIRE(result.wait_for(3s) == std::future_status::ready);
        return result.get();
    }

    trantor::EventLoopThread loopThread_;
    std::shared_ptr<runtime::BotClient> client_;
    std::shared_ptr<onebot11::OneBot11Server> server_;
};

}  // namespace

TEST_CASE("OneBot actions distinguish capabilities, unavailable login, and unknown routes", "[onebot][actions]") {
    OfflineActions actions;
    const Json capability = {{"yes", true}};
    CHECK(actions.data("can_send_image") == capability);
    CHECK(actions.data("can_send_record") == capability);
    actions.fails("get_login_info", Json::object(), 10003, "BotSession is not authenticated");
    actions.fails("fixture_unknown_action", Json::object(), 1404,
                  "Unsupported OneBot 11 action: fixture_unknown_action");
}

TEST_CASE("OneBot actions project cached friends and select a group member by ID", "[onebot][actions]") {
    OfflineActions actions;
    protocol::BotFriend friendEntry;
    friendEntry.uin = 20002;
    friendEntry.uid = "u_fixture_friend";
    friendEntry.nickname = "Fixture friend";
    friendEntry.remark = "Fixture remark";
    actions.client().contacts().setFriends({friendEntry}, {});

    protocol::BotGroupMember member;
    member.groupUin = 30003;
    member.uin = 20001;
    member.nickname = "Fixture admin";
    member.card = "Fixture card";
    member.level = 7;
    member.permission = protocol::GroupMemberPermission::Admin;
    protocol::BotGroupMember other = member;
    other.uin = 20003;
    other.permission = protocol::GroupMemberPermission::Member;
    actions.client().contacts().setGroupMembers(30003, {other, member});

    const Json expectedFriends = Json::array({
        {{"user_id", 20002}, {"nickname", "Fixture friend"}, {"remark", "Fixture remark"}},
    });
    CHECK(actions.data("get_friend_list") == expectedFriends);
    actions.fails("get_friend_list", {{"no_cache", true}}, 10003);

    const auto data = actions.data("get_group_member_info", {{"group_id", "30003"}, {"user_id", "20001"}});
    CHECK(data.at("group_id") == 30003);
    CHECK(data.at("user_id") == 20001);
    CHECK(data.at("nickname") == "Fixture admin");
    CHECK(data.at("card") == "Fixture card");
    CHECK(data.at("role") == "admin");
    CHECK(data.at("level") == "7");
    actions.fails("get_group_member_info", {{"group_id", 30003}, {"user_id", 20004}},
                  10004, "Group member not found");
}

TEST_CASE("OneBot actions read a private message in string format and reject group-only essence", "[onebot][actions]") {
    onebot11::OneBot11Config config;
    config.postFormat = "string";
    OfflineActions actions(config);
    protocol::BotMessage message;
    message.chatType = protocol::ChatType::Private;
    message.peerUin = message.senderUin = 20001;
    message.senderName = "Fixture sender";
    message.sequence = 42;
    message.timestamp = 1700000000;
    message.segments = {protocol::MessageSegment::makeText("[fixture] & text")};
    const auto id = actions.client().messageStore().record(message);
    const Json params = {{"message_id", std::to_string(id)}};

    const auto data = actions.data("get_msg", params);
    CHECK(data.at("message_type") == "private");
    CHECK(data.at("message_id") == id);
    CHECK(data.at("real_id") == 42);
    CHECK(data.at("sender").at("user_id") == 20001);
    CHECK(data.at("user_id") == 20001);
    CHECK(data.at("message") == "&#91;fixture&#93; &amp; text");
    CHECK(data.at("raw_message") == data.at("message"));
    CHECK_FALSE(data.contains("group_id"));
    actions.fails("set_essence_msg", params, 10004, "Group message not found for essence operation");
    actions.fails("delete_msg", {{"message_id", 0}}, 10002, "Missing or invalid 'message_id'");
    actions.fails("send_msg", {{"user_id", 20001}, {"message", "fixture"}}, 10003, "BotSession is not online");
}

TEST_CASE("OneBot actions distinguish malformed request flags from offline group and friend actions", "[onebot][actions]") {
    OfflineActions actions;
    actions.fails("set_group_add_request", {{"flag", "30003"}, {"approve", false}},
                  10002, "Invalid group request flag format");
    actions.fails("set_group_add_request", {{"flag", "30003:42:1"}, {"approve", false}, {"reason", "fixture"}},
                  10003, "BotSession is not online");
    actions.fails("set_group_whole_ban", {{"group_id", 30003}, {"enable", false}},
                  10003, "BotSession is not online");

    actions.client().contacts().learnIdentity(20001, "u_fixture_friend");
    actions.fails("set_friend_add_request", {{"user_id", 20001}, {"approve", true}},
                  10003, "BotSession is not online");
}

TEST_CASE("OneBot actions resolve a group reaction target from a cached message ID", "[onebot][actions]") {
    OfflineActions actions;
    protocol::BotMessage message;
    message.chatType = protocol::ChatType::Group;
    message.peerUin = 30003;
    message.sequence = 42;
    const auto id = actions.client().messageStore().record(message);

    actions.fails("set_msg_emoji_like", {{"message_id", id}, {"emoji_id", "66"}, {"set", false}},
                  10003, "BotSession is not online");
    actions.fails("set_msg_emoji_like", {{"message_id", id + 1}, {"emoji_id", "66"}, {"set", false}},
                  10002, "Missing message target or emoji code");
}

TEST_CASE("OneBot friend history distinguishes a missing peer from an offline session", "[onebot][actions]") {
    OfflineActions actions;
    actions.client().contacts().learnIdentity(20001, "u_fixture_friend");
    actions.fails("get_friend_msg_history", {{"count", 2}}, 10002, "Missing 'user_id'");
    actions.fails("get_friend_msg_history", {{"user_id", "20001"}, {"count", 2}},
                  10003, "BotSession is not online");
}

TEST_CASE("OneBot actions route forward retrieval and OCR aliases offline", "[onebot][actions]") {
    OfflineActions actions;
    actions.fails("get_forward_msg", {{"group_id", 30003}}, 10002, "Missing forward id");
    actions.fails("get_forward_msg", {{"message_id", "fixture-forward"}, {"group_id", 30003}}, 10003);

    for (const auto* name : {"ocr_image", ".ocr_image"}) {
        actions.fails(name, Json::object(), 10002, "Missing 'image'");
    }
    actions.fails("ocr_image", {{"image", "https://fixture.invalid/sample.png"}},
                  10003, "BotSession is not online");
}

TEST_CASE("OneBot file actions validate upload targets and dispatch group file lookups", "[onebot][actions]") {
    OfflineActions actions;
    actions.fails("upload_private_file", {{"user_id", 20001}, {"name", "fixture.txt"}},
                  10002, "Missing file path or target id");
    actions.fails("get_group_file_url", {{"group_id", 30003}}, 10002, "Missing 'group_id' or 'file_id'");
    actions.fails("get_group_file_url", {{"group_id", 30003}, {"file_id", "fixture-file"}}, 10003);
    actions.fails("create_group_file_folder", {{"group_id", 30003}, {"folder_id", "/"}},
                  10002, "Missing folder name");
}

TEST_CASE("OneBot actions fail offline Qzone and credentials requests without returning data", "[onebot][actions]") {
    OfflineActions actions;
    actions.fails("get_credentials", {{"domain", "qzone.qq.com"}}, 10003, "BotSession is not online");
    actions.fails("qzone_list_photos", {{"album_id", "fixture-album"}}, 10003, "BotSession is not online");
    actions.fails("qzone_publish", {{"content", "fixture post"}, {"visibility", "private"}},
                  10003, "BotSession is not online");
}

TEST_CASE("OneBot management actions return handler data and report handler errors", "[onebot][actions]") {
    onebot11::OneBot11Config config;
    config.managementOnly = true;
    config.managementHandler = [](const std::string& action, const Json& params)
        -> std::expected<Json, std::string> {
        if (action == "management/suki") return Json{{"enabled", params.at("enabled")}};
        return std::unexpected("fixture handler rejected action");
    };
    OfflineActions actions(config);
    const Json params = {{"enabled", true}};
    CHECK(actions.data("management/suki", params) == params);
    actions.fails("management/fixture_unknown", Json::object(), 10003, "fixture handler rejected action");
}
