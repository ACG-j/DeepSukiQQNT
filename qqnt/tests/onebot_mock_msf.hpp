#pragma once

#include <trantor/net/TcpConnection.h>
#include <trantor/net/TcpServer.h>


#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "sso_reply_fixture.hpp"

import deepsuki.qqnt.protocol.oidb;
import deepsuki.qqnt.codec.service_frame;
import deepsuki.qqnt.codec.sso;
import deepsuki.qqnt.codec.mini_proto;
import deepsuki.qqnt.codec.wire;

namespace deepsuki::qqnt::onebot_test {

using codec::ProtoWriter;
using messaging_test::buildSsoReplyFrame;

// Synthetic nodes: the sticker's download subtype is distinct from its display subtype.
inline std::vector<uint8_t> imageIndexNode(bool sticker) {
    ProtoWriter index;
    index.nestedField(1, [&](ProtoWriter& file) {
        file.varintField(1, 4096);
        file.stringField(4, sticker ? "sticker.gif" : "image.png");
        file.nestedField(5, [&](ProtoWriter& type) {
            type.varintField(1, 1);
            type.varintField(2, sticker ? 2000 : 1001);
        });
        file.varintField(6, 64);
        file.varintField(7, 48);
    });
    index.stringField(2, sticker ? "fixture-sticker" : "fixture-image");
    index.varintField(3, sticker ? 0 : 1);
    index.varintField(4, 1700000000);
    index.varintField(5, 3600);
    index.varintField(6, sticker ? 9 : 0);
    if (sticker) index.varintField(99, 42);  // Unknown descriptor field survives the message decoder.
    return index.take();
}

class Ob11MockMsf {
public:
    explicit Ob11MockMsf(trantor::EventLoop* loop)
        : msfServer_(loop, trantor::InetAddress("127.0.0.1", 0), "OB11MockMSF", true, false),
          signServer_(loop, trantor::InetAddress("127.0.0.1", 0), "OB11MockSign", true, false) {}

    ~Ob11MockMsf() {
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

    // Only the test thread asserts through Catch2. Record static labels, never frame data.
    std::string_view frameError() const { return frameError_.load(); }

    std::atomic<uint64_t> latestGroupSeq{558010};
    std::atomic<uint64_t> groupExtraCount{0};
    std::atomic<uint64_t> lastGroupHistoryStart{0};
    std::atomic<uint64_t> lastGroupHistoryEnd{0};
    uint16_t msfPort() const { return msfServer_.address().toPort(); }
    uint16_t signPort() const { return signServer_.address().toPort(); }
    std::array<uint8_t, 16> d2Key{};
    std::atomic<unsigned> imageDownloadCount{0};

    void pushGroupMessage(uint64_t groupUin, uint64_t senderUin, uint64_t seq, std::string_view text,
                          bool withImages = false) {
        ProtoWriter msg;
        msg.nestedField(1, [&](ProtoWriter& rh) {
            rh.varintField(1, senderUin);
            rh.stringField(2, "u_sender");
            rh.varintField(5, 10001);
            rh.nestedField(8, [&](ProtoWriter& grp) {
                grp.varintField(1, groupUin);
                grp.stringField(4, "SenderCard");
            });
        });
        msg.nestedField(2, [&](ProtoWriter& ch) {
            ch.varintField(1, 82);
            ch.varintField(4, 98765);
            ch.varintField(5, seq);
            ch.varintField(6, 1700000500);
        });
        msg.nestedField(3, [&](ProtoWriter& body) {
            body.nestedField(1, [&](ProtoWriter& rt) {
                rt.nestedField(2, [&](ProtoWriter& elem) {
                    elem.nestedField(1, [&](ProtoWriter& t) {
                        t.stringFieldAlways(1, text);
                    });
                });
                if (withImages) {
                    for (const bool sticker : {false, true}) {
                        if (sticker) {
                            rt.nestedField(2, [](ProtoWriter& elem) {
                                elem.nestedField(8, [](ProtoWriter& compat) {
                                    compat.stringField(2, "compat.gif");
                                });
                            });
                        }
                        rt.nestedField(2, [&](ProtoWriter& elem) {
                            elem.nestedField(53, [&](ProtoWriter& common) {
                                common.varintField(1, 48);
                                common.nestedField(2, [&](ProtoWriter& msgInfo) {
                                    msgInfo.nestedField(1, [&](ProtoWriter& image) {
                                        image.bytesField(1, imageIndexNode(sticker));
                                    });
                                    if (sticker) {
                                        msgInfo.nestedField(2, [](ProtoWriter& ext) {
                                            ext.nestedField(1, [](ProtoWriter& pic) { pic.varintField(1, 7); });
                                        });
                                    }
                                });
                                common.varintField(3, 20);
                            });
                        });
                    }
                    rt.nestedField(2, [](ProtoWriter& elem) {
                        elem.nestedField(8, [](ProtoWriter& compat) {
                            compat.stringField(2, "legacy.jpg");
                            compat.stringField(16, "https://example.invalid/legacy.jpg");
                        });
                    });
                }
            });
        });

        ProtoWriter push;
        push.messageField(1, msg.data());
        push.boolField(5, true);

        trantor::TcpConnectionPtr conn;
        {
            std::lock_guard lock(mutex_);
            conn = msfConn_;
        }
        if (conn && conn->connected()) {
            auto frame = buildSsoReplyFrame(
                0, "trpc.msg.olpush.OlPushService.MsgPush", 0, "", push.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(frame.data()), frame.size());
        }
    }

private:
    const char* handleMsfFrame(const trantor::TcpConnectionPtr& conn, std::span<const uint8_t> frame) {
        auto parsed = codec::parseServiceFrame(frame);
        if (!parsed.has_value()) return "Service frame";
        auto plain = codec::decryptServicePayload(*parsed, d2Key);
        if (!plain.has_value()) return "Service payload decryption";

        codec::Reader r(*plain);
        std::span<const uint8_t> headSpan;
        std::span<const uint8_t> bodySpan;
        if (!r.pref32Incl(headSpan)) return "SSO envelope header";
        if (!r.pref32Incl(bodySpan)) return "SSO envelope body";

        if (parsed->protocol == codec::ServiceProtocol::Protocol13) {
            codec::Reader hr(headSpan);
            std::string cmd;
            if (hr.pref32Incl(cmd) && cmd == "Heartbeat.Alive") {
                auto rep = buildSsoReplyFrame(
                    parsed->sequence, cmd, 0, "", bodySpan, d2Key);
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
        if (!hr.i32(seq)) return "P12 sequence";
        if (!hr.i32(subApp)) return "P12 sub-app";
        if (!hr.i32(loc)) return "P12 locale";
        if (!hr.u8(b)) return "P12 flag byte";
        if (!hr.raw(11, zeros)) return "P12 reserved bytes";
        if (!hr.pref32Incl(tgt)) return "P12 ticket";
        if (!hr.pref32Incl(cmd)) return "P12 command";

        if (cmd == "trpc.msg.register_proxy.RegisterProxy.SsoInfoSync") {
            ProtoWriter rsp;
            rsp.nestedField(7, [](ProtoWriter& reg) {
                reg.stringFieldAlways(2, "register success");
            }, true);
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "OidbSvcTrpcTcp.0xfe5_2") {
            ProtoWriter body;
            body.nestedField(2, [](ProtoWriter& g) {
                g.varintField(3, 666001);
                g.nestedField(4, [](ProtoWriter& info) {
                    info.varintField(3, 200);
                    info.varintField(4, 15);
                    info.stringField(5, "OB11TestGroup");
                });
            });
            auto oidb = protocol::encodeOidb(0xfe5, 2, body.data());
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", oidb, d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "OidbSvcTrpcTcp.0x11c4_200") {
            ++imageDownloadCount;
            const auto request = protocol::decodeOidb(bodySpan);
            if (!request.has_value()) return "0x11c4_200 OIDB request";
            const auto expectedBody = [](bool sticker) {
                ProtoWriter body;
                body.nestedField(1, [](ProtoWriter& head) {
                    head.nestedField(1, [](ProtoWriter& common) {
                        common.varintField(1, 1);
                        common.varintField(2, 200);
                    });
                    head.nestedField(2, [](ProtoWriter& scene) {
                        scene.varintField(101, 2);
                        scene.varintField(102, 1);
                        scene.varintField(200, 2);
                        scene.nestedField(202, [](ProtoWriter& group) { group.varintField(1, 666001); });
                    });
                    head.nestedField(3, [](ProtoWriter& client) { client.varintField(1, 2); });
                });
                body.nestedField(3, [&](ProtoWriter& download) {
                    download.bytesField(1, imageIndexNode(sticker));
                    download.nestedField(2, [](ProtoWriter& ext) {
                        ext.nestedField(2, [](ProtoWriter&) {}, true);
                    });
                });
                return body.take();
            };
            const bool sticker = request->body == expectedBody(true);
            const bool accepted = request->command == 0x11c4 && request->service == 200 &&
                request->reserved == 1 && (sticker || request->body == expectedBody(false));
            ProtoWriter oidb;
            oidb.varintField(1, 0x11c4);
            oidb.varintField(2, 200);
            if (accepted) {
                ProtoWriter body;
                body.nestedField(3, [&](ProtoWriter& download) {
                    download.stringField(1, "&rkey=fixture");
                    download.nestedField(3, [&](ProtoWriter& info) {
                        info.stringField(1, "example.invalid");
                        info.stringField(2, sticker ? "/sticker?id=2" : "/image?id=1");
                    });
                });
                oidb.messageField(4, body.data());
            } else {
                oidb.varintField(3, 170019002);
            }
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", oidb.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "OidbSvcTrpcTcp.0xcd4_1") {
            auto request = protocol::decodeOidb(bodySpan);
            if (!request.has_value()) return "0xcd4_1 OIDB request";
            const bool validCommand = request->command == 0xcd4;
            const bool validService = request->service == 1;
            auto oidb = protocol::encodeOidb(0xcd4, 1, {});
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", oidb, d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
            // These checks were non-fatal: send the same reply before reporting a mismatch.
            if (!validCommand && !validService) return "0xcd4_1 OIDB command and service";
            if (!validCommand) return "0xcd4_1 OIDB command";
            if (!validService) return "0xcd4_1 OIDB service";
        } else if (cmd == "trpc.group.long_msg_interface.MsgService.SsoSendLongMsg") {
            ProtoWriter rsp;
            rsp.nestedField(2, [](ProtoWriter& result) { result.stringField(3, "mock-forward-resid"); });
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "MessageSvc.PbSendMsg") {
            ProtoWriter rsp;
            rsp.varintField(1, 0);
            rsp.varintField(3, 1700000510);
            rsp.varintField(11, 7771);
            rsp.varintField(14, 1001);
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "OidbSvcTrpcTcp.0x88d_0") {
            ++groupExtraCount;
            ProtoWriter body;
            body.nestedField(1, [&](ProtoWriter& info) {
                info.varintField(1, 666001);
                info.nestedField(3, [&](ProtoWriter& res) {
                    res.varintField(22, latestGroupSeq.load());
                });
            });
            auto oidb = protocol::encodeOidb(0x88d, 0, body.data());
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", oidb, d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "trpc.msg.register_proxy.RegisterProxy.SsoGetGroupMsg" ||
                   cmd == "trpc.msg.msg_svc.MsgService.SsoGroupRecallMsg") {
            if (cmd == "trpc.msg.register_proxy.RegisterProxy.SsoGetGroupMsg") {
                uint64_t start = 0, end = 0;
                codec::ProtoReader outer(bodySpan);
                uint32_t f = 0, wt = 0;
                while (!outer.done() && outer.nextField(f, wt)) {
                    if (f == 1 && wt == 2) {
                        std::span<const uint8_t> info;
                        if (!outer.readBytes(info)) break;
                        codec::ProtoReader inner(info);
                        uint32_t inf = 0, iwt = 0;
                        while (!inner.done() && inner.nextField(inf, iwt)) {
                            if (inf == 2 && iwt == 0) (void)inner.readU64(start);
                            else if (inf == 3 && iwt == 0) (void)inner.readU64(end);
                            else (void)inner.skipField(iwt);
                        }
                    } else {
                        (void)outer.skipField(wt);
                    }
                }
                lastGroupHistoryStart = start;
                lastGroupHistoryEnd = end;
            }
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", {}, d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        } else if (cmd == "trpc.qq_new_tech.status_svc.StatusService.UnRegister") {
            ProtoWriter rsp;
            rsp.stringField(2, "bye");
            auto rep = buildSsoReplyFrame(seq, cmd, 0, "", rsp.data(), d2Key);
            conn->send(reinterpret_cast<const char*>(rep.data()), rep.size());
        }
        return nullptr;
    }

    std::atomic<const char*> frameError_{""};
    trantor::TcpServer msfServer_;
    trantor::TcpServer signServer_;
    std::mutex mutex_;
    trantor::TcpConnectionPtr msfConn_;
    std::string msfBuf_;
};

} // namespace deepsuki::qqnt::onebot_test
