#include <atomic>
#include <cstdint>
#include <catch2/catch_test_macros.hpp>

#include "deepsuki/qqnt/native/qqnt_api.h"
#include "sso_reply_fixture.hpp"

import std;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.codec.wire;
import deepsuki.qqnt.milky.server;
import deepsuki.qqnt.platform.profile;
import deepsuki.qqnt.protocol.highway_session;
import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.wtlogin.nt_login;

import nlohmann.json;
import mcpplibs.mwrap.trantor;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

namespace {

using codec::ProtoWriter;

using messaging_test::buildSsoReplyFrame;

class ExtMockMsf {
public:
    explicit ExtMockMsf(trantor::EventLoop* loop)
        : msfServer_(loop, trantor::InetAddress("127.0.0.1", 0), "ExtMockMSF", true, false),
          signServer_(loop, trantor::InetAddress("127.0.0.1", 0), "ExtMockSign", true, false) {}

    ~ExtMockMsf() {
        msfServer_.stop();
        signServer_.stop();
    }

    void start() {
        msfServer_.setConnectionCallback([this](const trantor::TcpConnectionPtr& conn) {
            std::lock_guard lock(mutex_);
            if (conn->connected()) msfConn_ = conn;
            else if (msfConn_ == conn) msfConn_.reset();
        });
        msfServer_.setRecvMessageCallback(
            [this](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
                msfBuf_.append(buf->peek(), buf->readableBytes());
                buf->retrieveAll();
                while (msfBuf_.size() >= 4) {
                    const uint32_t total = codec::loadBe32(reinterpret_cast<const uint8_t*>(msfBuf_.data()));
                    if (total < 4 || msfBuf_.size() < total) break;
                    std::vector<uint8_t> frame(msfBuf_.begin(), msfBuf_.begin() + total);
                    msfBuf_.erase(0, total);
                    if (const auto* error = handleMsfFrame(conn, frame)) frameError = error;
                }
            });
        signServer_.setRecvMessageCallback([](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
            buf->retrieveAll();
            const std::string body = R"({"sign":"0102","token":"0304","extra":"0506"})";
            conn->send(
                "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        });
        msfServer_.start();
        signServer_.start();
    }

    uint16_t msfPort() const { return msfServer_.address().toPort(); }
    uint16_t signPort() const { return signServer_.address().toPort(); }
    std::array<uint8_t, 16> d2Key{};
    std::atomic<const char*> frameError{""};
    std::atomic<int> muteMemberCount{0};
    std::atomic<int> highwayCount{0};

private:
    const char* handleMsfFrame(const trantor::TcpConnectionPtr& conn, std::span<const uint8_t> frame) {
        auto parsed = codec::parseServiceFrame(frame);
        if (!parsed) return "service frame";
        auto plain = codec::decryptServicePayload(*parsed, d2Key);
        if (!plain) return "service payload";

        codec::Reader r(*plain);
        std::span<const uint8_t> headSpan;
        std::span<const uint8_t> bodySpan;
        if (!r.pref32Incl(headSpan) || !r.pref32Incl(bodySpan)) return "SSO envelope";
        if (parsed->protocol == codec::ServiceProtocol::Protocol13) return nullptr;

        codec::Reader hr(headSpan);
        int32_t seq = 0;
        int32_t subApp = 0;
        int32_t loc = 0;
        uint8_t b = 0;
        std::span<const uint8_t> zeros;
        std::string tgt;
        std::string cmd;
        if (!hr.i32(seq) || !hr.i32(subApp) || !hr.i32(loc) || !hr.u8(b) ||
            !hr.raw(11, zeros) || !hr.pref32Incl(tgt) || !hr.pref32Incl(cmd)) return "P12 header";

        if (cmd == "trpc.msg.register_proxy.RegisterProxy.SsoInfoSync") {
            ProtoWriter rsp;
            rsp.nestedField(7, [](ProtoWriter& reg) { reg.stringFieldAlways(2, "register success"); }, true);
            auto out = buildSsoReplyFrame(seq, cmd, 0, {}, rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(out.data()), out.size());
        } else if (cmd == "OidbSvcTrpcTcp.0xfe7_3") {
            ProtoWriter memBody;
            memBody.varintField(1, 777001);
            memBody.nestedField(2, [](ProtoWriter& m) {
                m.nestedField(1, [](ProtoWriter& id) {
                    id.stringField(2, "u_target_222");
                    id.varintField(4, 222);
                });
                m.stringField(10, "TargetUser");
            });
            auto out = buildSsoReplyFrame(seq, cmd, 0, {}, protocol::encodeOidb(0xfe7, 3, memBody.data()), d2Key);
            conn->send(reinterpret_cast<const char*>(out.data()), out.size());
        } else if (cmd == "OidbSvcTrpcTcp.0x1253_1") {
            ++muteMemberCount;
            auto out = buildSsoReplyFrame(seq, cmd, 0, {}, protocol::encodeOidb(0x1253, 1, {}), d2Key);
            conn->send(reinterpret_cast<const char*>(out.data()), out.size());
        } else if (cmd == "MessageSvc.PbSendMsg") {
            ProtoWriter rsp;
            rsp.varintField(1, 0);
            rsp.varintField(3, 1700000900);
            rsp.varintField(11, 555);
            auto out = buildSsoReplyFrame(seq, cmd, 0, {}, rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(out.data()), out.size());
        } else if (cmd == "HttpConn.0x6ff_501") {
            ++highwayCount;
            ProtoWriter rsp;
            rsp.nestedField(1281, [](ProtoWriter& sub) {
                sub.bytesField(1, std::vector<uint8_t>{0xDE, 0xAD});
                sub.bytesField(2, std::vector<uint8_t>{0xBE, 0xEF});
                sub.nestedField(3, [](ProtoWriter& sa) {
                    sa.varintField(1, 1);
                    sa.nestedField(2, [](ProtoWriter& addr) {
                        addr.fixed32Field(2, 0x0100007F);  // 127.0.0.1
                        addr.varintField(3, 8080);
                    });
                });
            });
            auto out = buildSsoReplyFrame(seq, cmd, 0, {}, rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(out.data()), out.size());
        } else if (cmd == "trpc.qq_new_tech.status_svc.StatusService.UnRegister") {
            ProtoWriter rsp;
            rsp.stringField(2, "bye");
            auto out = buildSsoReplyFrame(seq, cmd, 0, {}, rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(out.data()), out.size());
        }
        return nullptr;
    }

    trantor::TcpServer msfServer_;
    trantor::TcpServer signServer_;
    std::mutex mutex_;
    trantor::TcpConnectionPtr msfConn_;
    std::string msfBuf_;
};

std::string sendHttpPost(trantor::EventLoop* loop, uint16_t port, std::string_view path, std::string_view token, std::string_view jsonBody) {
    auto p = std::make_shared<std::promise<std::string>>();
    auto f = p->get_future();
    auto acc = std::make_shared<std::string>();
    auto cli = std::make_shared<trantor::TcpClient>(loop, trantor::InetAddress("127.0.0.1", port), "MilkyHttpTest");
    std::string req =
        "POST " + std::string(path) + " HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Authorization: Bearer " + std::string(token) + "\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: " + std::to_string(jsonBody.size()) + "\r\n"
        "Connection: close\r\n\r\n" + std::string(jsonBody);
    loop->runInLoop([cli, p, acc, req = std::move(req)]() mutable {
        cli->setConnectionCallback([p, acc, req = std::move(req)](const trantor::TcpConnectionPtr& conn) {
            if (conn->connected()) conn->send(req);
            else p->set_value(*acc);
        });
        cli->setMessageCallback([acc](const trantor::TcpConnectionPtr&, trantor::MsgBuffer* buf) {
            acc->append(buf->peek(), buf->readableBytes());
            buf->retrieveAll();
        });
        cli->connect();
    });
    REQUIRE(f.wait_for(5s) == std::future_status::ready);
    return f.get();
}

}  // namespace

TEST_CASE("NTLogin P-256 ECDH, AES-256-GCM, SsoKeyExchange, and EasyLogin round-trip") {
    auto clientKeys = wtlogin::generateP256KeyPair();
    auto mockServerKeys = wtlogin::generateP256KeyPair();
    REQUIRE(clientKeys.has_value());
    REQUIRE(mockServerKeys.has_value());

    const std::array<uint8_t, 16> guid{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    auto req = wtlogin::buildSsoKeyExchangeRequest(
        10001, guid, *clientKeys, 1700000000, mockServerKeys->publicUncompressed);
    REQUIRE(req.has_value());

    // Synthetic server derives shared secret & responds with session key + ticket
    auto srvShare = wtlogin::deriveP256SharedSecret(*mockServerKeys, clientKeys->publicUncompressed);
    REQUIRE(srvShare.has_value());

    const std::array<uint8_t, 32> sessionKey{9, 8, 7, 6, 5, 4, 3, 2, 1};
    const std::vector<uint8_t> sessionTicket{0xAA, 0xBB, 0xCC};
    ProtoWriter secretPlain;
    secretPlain.bytesField(1, sessionKey);
    secretPlain.bytesField(2, sessionTicket);
    secretPlain.varintField(3, 3600);
    auto encSecret = wtlogin::aesGcmEncrypt(secretPlain.data(), *srvShare);
    REQUIRE(encSecret.has_value());

    ProtoWriter kexRsp;
    kexRsp.bytesField(1, *encSecret);
    kexRsp.bytesField(3, mockServerKeys->publicUncompressed);

    auto kexSess = wtlogin::parseSsoKeyExchangeResponse(kexRsp.data(), *clientKeys);
    REQUIRE(kexSess.has_value());
    CHECK(kexSess->sessionTicket == sessionTicket);

    auto prof = platform::ClientProfile::windows();
    const std::vector<uint8_t> a1{0x11, 0x22, 0x33};
    auto easyReq = wtlogin::buildNtLoginEasyLoginRequest(10001, "Dev", guid, prof, *kexSess, a1, "ck");
    REQUIRE(easyReq.has_value());

    // Synthetic EasyLogin reply
    ProtoWriter loginPlain;
    loginPlain.nestedField(1, [](ProtoWriter& h) {
        h.nestedField(4, [](ProtoWriter& e) { e.varintField(1, 0); }, true);
        h.nestedField(5, [](ProtoWriter& c) { c.stringField(1, "next-cookie"); });
    }, true);
    loginPlain.nestedField(2, [](ProtoWriter& b) {
        b.nestedField(1, [](ProtoWriter& t) {
            t.bytesField(3, std::vector<uint8_t>{1, 2});
            t.bytesField(4, std::vector<uint8_t>{3, 4});
            t.bytesField(5, std::vector<uint8_t>{5, 6});
            t.bytesField(6, std::vector<uint8_t>{7, 8});
        });
    });
    auto encLoginRsp = wtlogin::aesGcmEncrypt(loginPlain.data(), kexSess->sessionKey);
    REQUIRE(encLoginRsp.has_value());

    ProtoWriter forwardRsp;
    forwardRsp.bytesField(1, sessionTicket);
    forwardRsp.bytesField(3, *encLoginRsp);
    forwardRsp.varintField(4, 1);

    auto parsedEasy = wtlogin::parseNtLoginEasyLoginResponse(forwardRsp.data(), *kexSess);
    REQUIRE(parsedEasy.has_value());
    CHECK(parsedEasy->errCode == 0);
    CHECK(parsedEasy->cookie == "next-cookie");
    CHECK(parsedEasy->tickets.a2 == std::vector<uint8_t>{3, 4});
}

TEST_CASE("MilkyServer and Native C ABI operate cleanly against BotClient") {
    trantor::EventLoopThread loopThread;
    loopThread.run();
    auto* loop = loopThread.getLoop();

    ExtMockMsf mock(loop);
    mock.d2Key = {5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 1, 2, 3, 4};

    session::BotSessionConfig sessCfg;
    sessCfg.transport.msf.host = "127.0.0.1";
    sessCfg.ssoHeartbeatInterval = 300s;

    std::shared_ptr<session::BotSession> sess;
    std::shared_ptr<runtime::BotClient> client;
    std::unique_ptr<milky::MilkyServer> milkyServer;

    std::promise<void> readyPromise;
    auto readyFuture = readyPromise.get_future();
    loop->runInLoop([&]() {
        mock.start();
        sessCfg.transport.msf.port = mock.msfPort();
        sessCfg.transport.signUrl =
            "http://127.0.0.1:" + std::to_string(mock.signPort()) + "/sign";
        sess = std::make_shared<session::BotSession>(loop, sessCfg);
        client = std::make_shared<runtime::BotClient>(sess);

        milky::MilkyConfig mcfg;
        mcfg.host = "127.0.0.1";
        mcfg.port = 0;
        mcfg.accessToken = "milky-tok";
        milkyServer = std::make_unique<milky::MilkyServer>(loop, client, mcfg);
        milkyServer->start();
        readyPromise.set_value();
    });
    REQUIRE(readyFuture.wait_for(3s) == std::future_status::ready);
    const uint16_t mport = milkyServer->port();
    REQUIRE(mport != 0);

    std::array<uint8_t, 16> a2 = {0xAA, 0xBB};
    std::array<uint8_t, 16> d2 = {0xCC, 0xDD};
    sess->startWithCredentials(10001, "u_self", a2, d2, mock.d2Key);
    for (int i = 0; i < 50 && !sess->isOnline(); ++i) {
        std::this_thread::sleep_for(50ms);
    }
    REQUIRE(sess->isOnline());

    // Milky send_group_message + set_group_member_mute
    const std::string sendResp = sendHttpPost(
        loop,
        mport,
        "/api/send_group_message",
        "milky-tok",
        R"({"group_id":777001,"message":[{"type":"text","data":{"text":"milky hi"}}]})");
    const size_t sep1 = sendResp.find("\r\n\r\n");
    REQUIRE(sep1 != std::string::npos);
    auto j1 = nlohmann::json::parse(sendResp.substr(sep1 + 4));
    CHECK(j1.at("status") == "ok");
    CHECK(j1.at("data").at("message_seq") == 555);

    const std::string muteResp = sendHttpPost(
        loop,
        mport,
        "/api/set_group_member_mute",
        "milky-tok",
        R"({"group_id":777001,"user_id":222,"duration":60})");
    const size_t sep2 = muteResp.find("\r\n\r\n");
    REQUIRE(sep2 != std::string::npos);
    auto j2 = nlohmann::json::parse(muteResp.substr(sep2 + 4));
    CHECK(j2.at("retcode") == 0);
    CHECK(mock.muteMemberCount.load() == 1);

    // Highway session fetch via BotSession internal A2
    std::promise<std::expected<protocol::HighwaySessionResult, std::string>> hwPromise;
    auto hwFuture = hwPromise.get_future();
    client->fetchHighwaySession([&](auto res) { hwPromise.set_value(std::move(res)); });
    REQUIRE(hwFuture.wait_for(5s) == std::future_status::ready);
    const auto hwRes = hwFuture.get();
    REQUIRE(hwRes.has_value());
    CHECK(hwRes->sigSession == std::vector<uint8_t>{0xDE, 0xAD});
    REQUIRE(hwRes->serversByServiceType.contains(1));

    // Clean teardown of Milky/BotClient
    std::promise<void> stopPromise;
    auto stopFuture = stopPromise.get_future();
    loop->runInLoop([&]() {
        milkyServer->stop();
        milkyServer.reset();
        client.reset();
        sess.reset();
        stopPromise.set_value();
    });
    REQUIRE(stopFuture.wait_for(3s) == std::future_status::ready);

    CHECK(std::string_view(mock.frameError.load()) == "");

    // Native C ABI create / invoke / destroy smoke test
    CHECK(ds_qqnt_abi_version() == DS_QQNT_ABI_VERSION);
    ds_qqnt_handle_t native = ds_qqnt_create(R"({"protocol":"linux"})", nullptr, nullptr);
    REQUIRE(native != nullptr);
    CHECK(ds_qqnt_is_online(native) == 0);
    std::promise<std::pair<int32_t, std::string>> nativePromise;
    auto nativeFuture = nativePromise.get_future();
    REQUIRE(ds_qqnt_invoke_onebot11(
                native,
                "get_version_info",
                "{}",
                [](int32_t rc, const char* json, void* ud) {
                    static_cast<std::promise<std::pair<int32_t, std::string>>*>(ud)->set_value(
                        {rc, json ? json : ""});
                },
                &nativePromise) == 0);
    REQUIRE(nativeFuture.wait_for(3s) == std::future_status::ready);
    auto [nrc, njson] = nativeFuture.get();
    CHECK(nrc == 0);
    CHECK(nlohmann::json::parse(njson).at("data").at("app_name") == "DeepSuki-QQNT");

    // Repeated invoke reuses the persistent internal OneBot11Server cleanly
    std::promise<std::pair<int32_t, std::string>> nativePromise2;
    auto nativeFuture2 = nativePromise2.get_future();
    REQUIRE(ds_qqnt_invoke_onebot11(
                native,
                "get_status",
                "{}",
                [](int32_t rc, const char* json, void* ud) {
                    static_cast<std::promise<std::pair<int32_t, std::string>>*>(ud)->set_value(
                        {rc, json ? json : ""});
                },
                &nativePromise2) == 0);
    REQUIRE(nativeFuture2.wait_for(3s) == std::future_status::ready);
    auto [nrc2, njson2] = nativeFuture2.get();
    CHECK(nrc2 == 0);
    CHECK(nlohmann::json::parse(njson2).at("data").at("online") == false);
    ds_qqnt_destroy(native);
}
