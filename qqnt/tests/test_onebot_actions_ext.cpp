#include <catch2/catch_test_macros.hpp>

import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.onebot11.action_group_web;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.server;
import deepsuki.qqnt.protocol.account_ext;
import deepsuki.qqnt.protocol.contact_types;
import deepsuki.qqnt.protocol.message_types;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.runtime.contact_cache;
import deepsuki.qqnt.runtime.message_id_store;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.session.bot_session_types;

import nlohmann.json;
import mcpplibs.mwrap.trantor;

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

TEST_CASE("get_recent_contact returns deduplicated newest chats and get_online_clients returns empty array", "[onebot_ext]") {
    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    auto session = std::make_shared<session::BotSession>(loop, session::BotSessionConfig{});
    auto client = std::make_shared<runtime::BotClient>(session);
    onebot11::OneBot11Config cfg;
    cfg.enableHttp = cfg.enableWs = cfg.enableHeartbeats = false;
    onebot11::OneBot11Server server(loop, client, cfg);

    client->contacts().setFriends({protocol::BotFriend{.uin = 2001, .nickname = "Alice", .remark = "A"}}, {});
    client->contacts().setGroups({protocol::BotGroup{.groupUin = 3001, .groupName = "Dev"}});

    protocol::BotMessage m1;
    m1.chatType = protocol::ChatType::Private;
    m1.peerUin = 2001;
    m1.senderUin = 2001;
    m1.timestamp = 100;
    m1.segments.push_back(protocol::MessageSegment::makeText("old"));
    client->messageStore().record(m1);

    protocol::BotMessage m2;
    m2.chatType = protocol::ChatType::Group;
    m2.peerUin = 3001;
    m2.senderUin = 2001;
    m2.timestamp = 200;
    m2.segments.push_back(protocol::MessageSegment::makeText("group hi"));
    client->messageStore().record(m2);

    protocol::BotMessage m3 = m1;
    m3.timestamp = 300;
    m3.segments = {protocol::MessageSegment::makeText("new")};
    client->messageStore().record(m3);

    const auto recent = invoke(loop, server, "get_recent_contact", {{"count", 10}});
    REQUIRE(recent.at("retcode") == 0);
    const auto& data = recent.at("data");
    REQUIRE(data.size() == 2);
    CHECK(data[0].at("peerUin") == "2001");
    CHECK(data[0].at("chatType") == 1);
    CHECK(data[0].at("peerName") == "Alice");
    CHECK(data[0].at("lastestMsg").at("text") == "new");
    CHECK(data[1].at("peerUin") == "3001");
    CHECK(data[1].at("chatType") == 2);
    CHECK(data[1].at("peerName") == "Dev");

    const auto clients = invoke(loop, server, "get_online_clients", {});
    REQUIRE(clients.at("retcode") == 0);
    CHECK(clients.at("data").at("clients").is_array());
    CHECK(clients.at("data").at("clients").empty());
}

TEST_CASE("Unidirectional friend list 0xe17_0 and pttTrans codecs encode and decode wire format", "[onebot_ext]") {
    const auto req = protocol::buildUnidirectionalFriendListOidb(123456, 50);
    const auto env = protocol::decodeOidb(req);
    REQUIRE(env.has_value());
    CHECK(env->command == 0xe17);
    CHECK(env->service == 0);

    codec::ProtoWriter respBody;
    respBody.stringField(3, R"({"ActionStatus":"OK","ErrorCode":0,"rpt_block_list":[{"uin":10001}]})");
    codec::ProtoWriter respEnv;
    respEnv.varintField(1, 0xe17);
    respEnv.varintField(2, 0);
    respEnv.varintField(3, 0);
    respEnv.bytesField(4, respBody.data());
    const auto parsedJson = protocol::parseUnidirectionalFriendListOidb(respEnv.data());
    REQUIRE(parsedJson.has_value());
    CHECK(parsedJson->find("rpt_block_list") != std::string::npos);

    protocol::PttTransRequest pttReq;
    pttReq.isGroup = true;
    pttReq.msgId = 42;
    pttReq.senderUin = 1001;
    pttReq.peerUin = 2002;
    pttReq.uuid = "uuid-abc";
    pttReq.md5Hex = "0123456789ABCDEF0123456789ABCDEF";
    pttReq.duration = 5;
    pttReq.fileSize = 1024;
    pttReq.format = 1;
    const auto encodedPtt = protocol::buildPttTransReq(pttReq);
    CHECK(protocol::pttTransCommand(true) == "pttTrans.TransGroupPttReq");
    CHECK(protocol::pttTransCommand(false) == "pttTrans.TransC2CPttReq");
    const std::string encodedStr(encodedPtt.begin(), encodedPtt.end());
    CHECK(encodedStr.find("0123456789abcdef0123456789abcdef") != std::string::npos);

    codec::ProtoWriter pushItem;
    pushItem.varintField(1, 42);
    pushItem.stringField(8, "hello voice");
    codec::ProtoWriter pushOuter;
    pushOuter.varintField(1, 1);
    pushOuter.bytesField(2, pushItem.data());
    const auto push = protocol::parsePttTransPush(pushOuter.data());
    CHECK(push.msgId == 42);
    CHECK(push.text == "hello voice");

    codec::ProtoWriter respItem;
    respItem.varintField(2, 0);
    respItem.stringField(9, "inline text");
    codec::ProtoWriter pttResp;
    pttResp.varintField(1, 1);
    pttResp.bytesField(2, respItem.data());
    const auto parsedPtt = protocol::parsePttTransResp(true, pttResp.data());
    REQUIRE(parsedPtt.has_value());
    CHECK(parsedPtt->text == "inline text");
}

TEST_CASE("Avatar extra, set_qq_profile OIDB, and validation for new profile/avatar/qzone actions", "[onebot_ext]") {
    const auto extra = protocol::buildGroupAvatarExtra(666001);
    REQUIRE_FALSE(extra.empty());
    std::uint64_t type = 0, groupUin = 0, f5 = 0, f6 = 0;
    codec::ProtoReader reader(extra);
    std::uint32_t field = 0;
    std::uint32_t wt = 0;
    while (reader.nextField(field, wt)) {
        if (field == 1) REQUIRE(reader.readU64(type));
        else if (field == 2) REQUIRE(reader.readU64(groupUin));
        else if (field == 5) REQUIRE(reader.readU64(f5));
        else if (field == 6) REQUIRE(reader.readU64(f6));
        else REQUIRE(reader.skipField(wt));
    }
    REQUIRE_FALSE(reader.failed());
    CHECK(type == 101);
    CHECK(groupUin == 666001);
    CHECK(f5 == 3);
    CHECK(f6 == 1);

    protocol::ProfileUpdate update;
    update.nickname = "Seika";
    update.personalNote = "Hello";
    update.sex = 2;
    const auto env = protocol::decodeOidb(protocol::buildSetProfileOidb(123456, update));
    REQUIRE(env.has_value());
    CHECK(env->command == 0x112a);
    CHECK(env->service == 2);

    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    auto session = std::make_shared<session::BotSession>(loop, session::BotSessionConfig{});
    auto client = std::make_shared<runtime::BotClient>(session);
    onebot11::OneBot11Config cfg;
    cfg.enableHttp = cfg.enableWs = cfg.enableHeartbeats = false;
    onebot11::OneBot11Server server(loop, client, cfg);

    CHECK(invoke(loop, server, "set_qq_profile", {}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "set_qq_profile", {{"sex", 9}}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "set_qq_profile", {{"nickname", "Seika"}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "set_qq_avatar", {}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "set_qq_avatar", {{"file", "base64://YQ=="}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "set_group_portrait", {{"group_id", 666001}}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "set_group_portrait", {{"group_id", 666001}, {"file", "base64://YQ=="}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "qzone_like", {}).at("retcode") == 10003);
}

TEST_CASE("Phase 3 wired group file, set_group_owner, and extended set_online_status actions validate params", "[onebot_ext]") {
    trantor::EventLoopThread thread;
    thread.run();
    auto* loop = thread.getLoop();
    auto session = std::make_shared<session::BotSession>(loop, session::BotSessionConfig{});
    auto client = std::make_shared<runtime::BotClient>(session);
    onebot11::OneBot11Config cfg;
    cfg.enableHttp = cfg.enableWs = cfg.enableHeartbeats = false;
    onebot11::OneBot11Server server(loop, client, cfg);

    // Group file actions routed and validated (10002 missing params, 10003 offline session)
    CHECK(invoke(loop, server, "get_group_files_by_folder", {}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "get_group_files_by_folder", {{"group_id", 666001}, {"folder_id", "/sub"}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "get_group_file_system_info", {}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "get_group_file_system_info", {{"group_id", 666001}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "move_group_file", {{"group_id", 666001}}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "move_group_file", {{"group_id", 666001}, {"file_id", "/a.txt"}, {"target_directory", "/sub"}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "rename_group_file_folder", {{"group_id", 666001}}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "rename_group_file_folder", {{"group_id", 666001}, {"folder_id", "/sub"}, {"new_folder_name", "renamed"}}).at("retcode") == 10003);

    // set_group_owner wired to BotClient::transferGroupOwner
    CHECK(invoke(loop, server, "set_group_owner", {{"group_id", 666001}}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "set_group_owner", {{"group_id", 666001}, {"user_id", 10001}}).at("retcode") == 10003);

    // set_online_status accepts ext_status, battery_status, and custom fields
    CHECK(invoke(loop, server, "set_online_status", {
        {"status", 10},
        {"ext_status", 1000},
        {"battery_status", 80},
        {"custom_face_id", 123},
        {"custom_wording", "coding"},
        {"custom_face_type", 1},
    }).at("retcode") == 10003);

    // Phase 4 group file rename (0x6d6_4) and persist/trans (0x6d9_0)
    CHECK(invoke(loop, server, "rename_group_file", {{"group_id", 666001}}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "rename_group_file", {
        {"group_id", 666001},
        {"file_id", "/a.txt"},
        {"parent_directory", "/"},
        {"new_file_name", "b.txt"},
    }).at("retcode") == 10003);
    CHECK(invoke(loop, server, "trans_group_file", {{"group_id", 666001}}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "trans_group_file", {{"group_id", 666001}, {"file_id", "/a.txt"}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "persist_group_file", {{"group_id", 666001}}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "persist_group_file", {{"group_id", 666001}, {"file_id", "/a.txt"}}).at("retcode") == 10003);

    // Phase 6 wired helpers: get_clientkey, set_pin_group, set_pin_friend, get_friend_requests
    CHECK(invoke(loop, server, "get_clientkey", {}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "set_pin_group", {}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "set_pin_group", {{"group_id", 666001}, {"is_pin", true}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "set_group_top", {{"group_id", 666001}, {"pin", false}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "set_pin_friend", {}).at("retcode") == 10002);
    CHECK(invoke(loop, server, "set_pin_friend", {{"user_id", 10001}, {"is_pin", true}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "set_friend_top", {{"user_id", 10001}, {"pin", false}}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "get_friend_requests", {}).at("retcode") == 10003);
    CHECK(invoke(loop, server, "get_doubt_friends_add_request", {}).at("retcode") == 10003);
}
