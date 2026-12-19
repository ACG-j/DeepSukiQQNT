#pragma once

#include "deepsuki/qqnt/codec/service_frame.hpp"
#include "deepsuki/qqnt/codec/sso.hpp"
#include "deepsuki/qqnt/protocol/contact_services.hpp"
#include "deepsuki/qqnt/protocol/system_services.hpp"

#include <trantor/net/TcpConnection.h>
#include <trantor/net/TcpServer.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"
#include "sso_reply_fixture.hpp"

namespace deepsuki::qqnt::messaging_test {

using codec::ProtoWriter;

class MockMsfRuntimeServer {
public:
    explicit MockMsfRuntimeServer(trantor::EventLoop* loop)
        : loop_(loop),
          msfServer_(loop, trantor::InetAddress("127.0.0.1", 0), "MockRuntimeMSF", true, false),
          signServer_(loop, trantor::InetAddress("127.0.0.1", 0), "MockRuntimeSign", true, false) {}

    ~MockMsfRuntimeServer() {
        msfServer_.stop();
        signServer_.stop();
    }

    void start() {
        msfServer_.setConnectionCallback([this](const trantor::TcpConnectionPtr& conn) {
            std::lock_guard lock(mutex_);
            if (conn->connected()) {
                msfConn_ = conn;
            } else if (msfConn_ == conn) {
                msfConn_.reset();
            }
        });
        msfServer_.setRecvMessageCallback(
            [this](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
                msfBuf_.append(buf->peek(), buf->readableBytes());
                buf->retrieveAll();
                while (msfBuf_.size() >= 4) {
                    const uint32_t total =
                        codec::loadBe32(reinterpret_cast<const uint8_t*>(msfBuf_.data()));
                    if (total < 4 || msfBuf_.size() < total) {
                        break;
                    }
                    std::vector<uint8_t> frame(msfBuf_.begin(), msfBuf_.begin() + total);
                    msfBuf_.erase(0, total);
                    if (const auto* error = handleMsfFrame(conn, frame)) {
                        frameError_ = error;
                    }
                }
            });
        signServer_.setRecvMessageCallback(
            [](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
                buf->retrieveAll();
                const std::string body = R"({"sign":"0102","token":"0304","extra":"0506"})";
                const std::string resp =
                    "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                    std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
                conn->send(resp);
            });
        msfServer_.start();
        signServer_.start();
    }

    // Only the test thread may assert through Catch2. Record static labels, never frame data.
    std::string_view frameError() const { return frameError_.load(); }

    uint16_t msfPort() const { return msfServer_.address().toPort(); }
    uint16_t signPort() const { return signServer_.address().toPort(); }
    std::array<uint8_t, 16> d2Key{};
    bool paginate{false};
    std::function<void()> beforeSendReply;
    std::atomic<int> friendPullCount{0};
    std::atomic<int> memberPullCount{0};
    std::atomic<int> sendMsgCount{0};
    std::atomic<int> pushAckCount{0};
    std::vector<uint8_t> lastPushAckBody;
    std::vector<uint8_t> lastSendBody;

    std::vector<uint8_t> copyLastSendBody() {
        std::lock_guard lock(mutex_);
        return lastSendBody;
    }

    void pushServerSso(std::string_view cmd, std::span<const uint8_t> payload) {
        trantor::TcpConnectionPtr conn;
        {
            std::lock_guard lock(mutex_);
            conn = msfConn_;
        }
        if (conn && conn->connected()) {
            auto frame = buildSsoReplyFrame(0, cmd, 0, {}, payload, d2Key);
            conn->send(reinterpret_cast<const char*>(frame.data()), frame.size());
        }
    }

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

        if (parsed->protocol == codec::ServiceProtocol::Protocol13) {
            codec::Reader hr(headSpan);
            std::string cmd;
            if (!hr.pref32Incl(cmd)) return "P13 command";
            if (cmd == "Heartbeat.Alive") {
                auto rep = buildSsoReplyFrame(parsed->sequence, cmd, 0, {}, bodySpan, d2Key);
                conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
            }
            return nullptr;
        }

        codec::Reader hr(headSpan);
        int32_t seq = 0;
        int32_t subApp = 0;
        int32_t loc = 0;
        uint8_t b = 0;
        std::span<const uint8_t> zeros;
        std::string tgt;
        std::string cmd;
        if (!hr.i32(seq) || !hr.i32(subApp) || !hr.i32(loc) || !hr.u8(b) || !hr.raw(11, zeros)) {
            return "P12 header";
        }
        if (!hr.pref32Incl(tgt) || !hr.pref32Incl(cmd)) return "P12 ticket or command";

        if (cmd == "trpc.msg.register_proxy.RegisterProxy.SsoInfoSync") {
            ProtoWriter rsp;
            rsp.nestedField(7, [](ProtoWriter& reg) {
                reg.stringFieldAlways(2, "register success");
            }, true);
            auto rep = buildSsoReplyFrame(seq, cmd, 0, {}, rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "OidbSvcTrpcTcp.0xfd4_1" && paginate && friendPullCount == 0) {
            ++friendPullCount;
            ProtoWriter body;
            body.bytesField(2, friendCookie);
            body.boolField(3, false);
            body.nestedField(101, [](ProtoWriter& f) {
                f.stringField(1, "u_first_friend");
                f.varintField(3, 888000);
            });
            body.nestedField(102, [](ProtoWriter& category) {
                category.varintField(1, 1);
                category.stringField(2, "First page");
            });
            auto oidb = protocol::encodeOidb(0xfd4, 1, body.data());
            auto rep = buildSsoReplyFrame(seq, cmd, 0, {}, oidb, d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "OidbSvcTrpcTcp.0xfd4_1") {
            const bool valid = !paginate ||
                std::ranges::equal(bodySpan, protocol::buildFetchFriendsOidb(13, 0, friendCookie));
            ++friendPullCount;
            ProtoWriter body;
            body.varintField(1, 1);
            body.boolField(3, true);
            body.nestedField(101, [](ProtoWriter& f) {
                f.stringField(1, "u_friend_888");
                f.varintField(2, 0);
                f.varintField(3, 888001);
                f.nestedField(10001, [](ProtoWriter& entry) {
                    entry.varintField(1, 1);
                    entry.nestedField(2, [](ProtoWriter& sub) {
                        sub.nestedField(2, [](ProtoWriter& s) {
                            s.varintField(1, 20002);
                            s.stringField(2, "AliceFriend");
                        });
                    });
                });
            });
            auto oidb = protocol::encodeOidb(0xfd4, 1, body.data());
            auto rep = buildSsoReplyFrame(seq, cmd, valid ? 0 : 1, {}, oidb, d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "OidbSvcTrpcTcp.0xfe7_3") {
            const bool first = ++memberPullCount == 1;
            const auto cookie = first ? std::span<const uint8_t>{} : std::span<const uint8_t>{memberCookie};
            const bool valid = std::ranges::equal(bodySpan, protocol::buildFetchGroupMembersOidb(555001, cookie));
            ProtoWriter body;
            body.varintField(1, 555001);
            body.nestedField(2, [first](ProtoWriter& member) {
                member.nestedField(1, [first](ProtoWriter& id) {
                    id.stringField(2, first ? "u_first_member" : "u_friend_888");
                    id.varintField(4, first ? 888002 : 888001);
                });
                member.nestedField(11, [first](ProtoWriter& card) {
                    card.stringField(2, first ? "Bob" : "Group Alice");
                });
            });
            if (first) body.bytesField(15, memberCookie);
            auto oidb = protocol::encodeOidb(0xfe7, 3, body.data());
            auto rep = buildSsoReplyFrame(seq, cmd, valid ? 0 : 1, {}, oidb, d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "MessageSvc.PbSendMsg") {
            {
                std::lock_guard lock(mutex_);
                lastSendBody.assign(bodySpan.begin(), bodySpan.end());
            }
            ++sendMsgCount;
            if (beforeSendReply) beforeSendReply();
            ProtoWriter rsp;
            rsp.varintField(1, 0);
            rsp.varintField(3, 1700000100);
            rsp.varintField(11, 4201);
            rsp.varintField(14, 1001);
            auto rep = buildSsoReplyFrame(seq, cmd, 0, {}, rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "trpc.msg.olpush.OlPushService.SsoPushAck") {
            {
                std::lock_guard lock(mutex_);
                lastPushAckBody.assign(bodySpan.begin(), bodySpan.end());
            }
            ++pushAckCount;
            auto rep = buildSsoReplyFrame(seq, cmd, 0, {}, {}, d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "trpc.qq_new_tech.status_svc.StatusService.UnRegister") {
            ProtoWriter rsp;
            rsp.stringField(2, "bye");
            auto rep = buildSsoReplyFrame(seq, cmd, 0, {}, rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        }
        return nullptr;
    }

    std::atomic<const char*> frameError_{""};
    static constexpr std::array<uint8_t, 2> friendCookie{0, 13};
    static constexpr std::array<uint8_t, 2> memberCookie{42, 0};
    trantor::EventLoop* loop_;
    trantor::TcpServer msfServer_;
    trantor::TcpServer signServer_;
    std::mutex mutex_;
    trantor::TcpConnectionPtr msfConn_;
    std::string msfBuf_;
};

}  // namespace deepsuki::qqnt::messaging_test
