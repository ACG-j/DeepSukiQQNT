#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <trantor/net/EventLoopThread.h>

import std;
import deepsuki.qqnt.onebot11.action_group_web;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.session.bot_session_types;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

namespace {

nlohmann::json invoke(
    trantor::EventLoop* loop,
    onebot11::OneBot11Server& server,
    const std::string& action,
    const nlohmann::json& params) {
    auto promise = std::make_shared<std::promise<nlohmann::json>>();
    auto future = promise->get_future();
    loop->runInLoop([&, promise, action, params] {
        server.invokeAction(action, params, [promise](nlohmann::json resp) {
            promise->set_value(std::move(resp));
        });
    });
    REQUIRE(future.wait_for(3s) == std::future_status::ready);
    return future.get();
}

}  // namespace

TEST_CASE("get_friends_with_category groups cached friends by sorted category", "[onebot_ext]") {
    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    auto session = std::make_shared<session::BotSession>(loop, session::BotSessionConfig{});
    auto client = std::make_shared<runtime::BotClient>(session);
    onebot11::OneBot11Config cfg;
    cfg.enableHttp = cfg.enableWs = cfg.enableHeartbeats = false;
    onebot11::OneBot11Server server(loop, client, cfg);

    protocol::BotFriendCategory catB{.id = 2, .name = "Work", .memberCount = 1, .sortId = 2};
    protocol::BotFriendCategory catA{.id = 1, .name = "Friends", .memberCount = 1, .sortId = 1};
    protocol::BotFriend f1{.uin = 1001, .nickname = "Alice", .remark = "A", .categoryId = 2};
    protocol::BotFriend f2{.uin = 1002, .nickname = "Bob", .remark = "B", .categoryId = 1};
    protocol::BotFriend f3{.uin = 1003, .nickname = "Carol", .remark = "", .categoryId = 99};
    client->contacts().setFriends({f1, f2, f3}, {catB, catA});

    const auto resp = invoke(loop, server, "get_friends_with_category", {});
    REQUIRE(resp.at("retcode") == 0);
    const auto& data = resp.at("data");
    REQUIRE(data.is_array());
    REQUIRE(data.size() == 3);
    CHECK(data[0].at("categoryId") == 1);
    CHECK(data[0].at("categoryName") == "Friends");
    CHECK(data[0].at("buddyList").size() == 1);
    CHECK(data[0].at("buddyList")[0].at("user_id") == 1002);
    CHECK(data[1].at("categoryId") == 2);
    CHECK(data[1].at("buddyList")[0].at("user_id") == 1001);
    CHECK(data[2].at("categoryId") == 99);
    CHECK(data[2].at("categoryMbCount") == 1);
}

TEST_CASE("download_file saves base64 safely and rejects invalid schemes", "[onebot_ext]") {
    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    auto session = std::make_shared<session::BotSession>(loop, session::BotSessionConfig{});
    auto client = std::make_shared<runtime::BotClient>(session);
    onebot11::OneBot11Config cfg;
    cfg.enableHttp = cfg.enableWs = cfg.enableHeartbeats = false;
    onebot11::OneBot11Server server(loop, client, cfg);

    CHECK(invoke(loop, server, "download_file", {}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "download_file", {{"url", "ftp://example.com/a"}}).at("retcode") == 10002);

    const auto resp = invoke(loop, server, "download_file", {
        {"base64", "aGVsbG8="},
        {"name", "../../evil/hello.txt"},
    });
    REQUIRE(resp.at("retcode") == 0);
    const std::filesystem::path savedPath(resp.at("data").at("file").get<std::string>());
    CHECK(savedPath.filename() == "hello.txt");
    CHECK(savedPath.parent_path().filename() == "deepsuki-downloads");
    std::ifstream in(savedPath, std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(content == "hello");
    std::error_code ec;
    std::filesystem::remove(savedPath, ec);
}

TEST_CASE("set_self_longnick validates string parameter and allows empty string", "[onebot_ext]") {
    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    auto session = std::make_shared<session::BotSession>(loop, session::BotSessionConfig{});
    auto client = std::make_shared<runtime::BotClient>(session);
    onebot11::OneBot11Config cfg;
    cfg.enableHttp = cfg.enableWs = cfg.enableHeartbeats = false;
    onebot11::OneBot11Server server(loop, client, cfg);

    CHECK(invoke(loop, server, "set_self_longnick", {}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "set_self_longnick", {{"longNick", 123}}).at("retcode") == 10002);
    // Offline session returns 10003 after passing parameter validation.
    CHECK(invoke(loop, server, "set_self_longnick", {{"long_nick", ""}}).at("retcode") == 10003);
}

TEST_CASE("Group web helpers encode forms and parse notice and honor payloads", "[onebot_ext]") {
    CHECK(onebot11::urlEncodeForm("a b&c=1\n") == "a%20b%26c%3D1%0A");

    const nlohmann::json noticeRoot = {
        {"ec", 0},
        {"inst", {{{"notice_id", "n1"}, {"u", 10001}, {"pubt", 1700000000},
                   {"msg", {{"text", "hi &amp; &lt;all&gt;"}, {"pics", {{{"id", "p1"}, {"w", "100"}, {"h", "200"}}}}}}}}},
        {"feeds", {{{"notice_id", "n2"}, {"u", 10002}, {"pubt", 1700000001},
                    {"msg", {{"text", "second"}}}}}},
    };
    const auto notices = onebot11::parseGroupNoticeJson(noticeRoot);
    REQUIRE(notices.has_value());
    REQUIRE(notices->size() == 2);
    CHECK((*notices)[0].at("notice_id") == "n1");
    CHECK((*notices)[0].at("message").at("text") == "hi & <all>");
    CHECK((*notices)[0].at("message").at("images")[0].at("id") == "p1");
    CHECK((*notices)[1].at("notice_id") == "n2");
    CHECK_FALSE(onebot11::parseGroupNoticeJson({{"ec", 1}}).has_value());

    const std::string html =
        R"(<html><script>window.__INITIAL_STATE__={"talkativeList":[{"uin":11,"name":"Dragon","avatar":"https://a/1","desc":"3 days","day_count":3}],"actorList":[{"uin":22,"name":"Spark","avatar":"https://a/2","desc":"hot"}]};</script></html>)";
    const auto honor = onebot11::parseGroupHonorHtml(666001, "all", html);
    REQUIRE(honor.has_value());
    CHECK(honor->at("group_id") == 666001);
    CHECK(honor->at("current_talkative").at("user_id") == 11);
    CHECK(honor->at("talkative_list").size() == 1);
    CHECK(honor->at("performer_list")[0].at("user_id") == 22);
    CHECK_FALSE(onebot11::parseGroupHonorHtml(666001, "all", "<html>empty</html>").has_value());
}
