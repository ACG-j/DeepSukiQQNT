#include "session_mock_msf.hpp"

#include <stdexcept>
#include <trantor/net/EventLoop.h>

#include <array>
#include <string_view>
#include <utility>
#include <vector>

#include "session_mock_channel.hpp"
#include "session_mock_login.hpp"
#include "deepsuki/qqnt/codec/sso.hpp"

#include "deepsuki/qqnt/codec/mini_proto.hpp"
#include "deepsuki/qqnt/codec/wire.hpp"
#include "deepsuki/qqnt/crypto/tea.hpp"

using namespace deepsuki::qqnt;

namespace session_lifecycle_test {
namespace {

std::vector<std::uint8_t> buildSsoReplyFrame(
    std::int32_t seq, std::string_view cmd, std::int32_t retcode, std::string_view extra,
    std::span<const std::uint8_t> body, codec::EncryptType enc,
    std::span<const std::uint8_t, 16> d2Key, std::string_view uin) {
    codec::Writer head;
    head.i32(seq);
    head.i32(retcode);
    head.pref32Incl(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(extra.data()), extra.size()));
    head.pref32Incl(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(cmd.data()), cmd.size()));
    head.pref32Incl({}); // cookies
    head.i32(0);         // dataFlag = 0
    head.pref32Incl({}); // reserve

    const auto sso = codec::buildSsoFrame(head.data(), body);
    return codec::buildServiceFrame(
        codec::ServiceProtocol::Protocol12, enc, uin, seq, sso, d2Key, {});
}

} // namespace

MockMsf::MockMsf(trantor::EventLoop* loop, MockChannel& channel, MockLogin& login)
    : loop_(loop), channel_(channel), login_(login),
      msfServer_(loop, trantor::InetAddress("127.0.0.1", 0), "MockMSF", true, false) {}

void MockMsf::start(std::uint64_t uin) {
    mockUin_ = uin;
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
                const auto total = codec::loadBe32(
                    reinterpret_cast<const std::uint8_t*>(msfBuf_.data()));
                if (total < 4 || msfBuf_.size() < total) break;
                std::vector<std::uint8_t> frame(msfBuf_.begin(), msfBuf_.begin() + total);
                msfBuf_.erase(0, total);
                // Catch2 assertions belong to the test thread, not this event loop.
                try {
                    handleMsfFrame(conn, frame);
                } catch (...) {
                    if (!frameFailure_) frameFailure_ = std::current_exception();
                    conn->forceClose();
                    return;
                }
            }
        });
    msfServer_.start();
    port_ = msfServer_.address().toPort();
}

void MockMsf::stop() {
    msfServer_.stop();
    msfConn_.reset();
}

void MockMsf::setRegisterMessage(std::string msg) {
    std::lock_guard lock(mutex_);
    registerMessage_ = std::move(msg);
}

void MockMsf::closeMsfConnection() {
    loop_->runInLoop([this] {
        trantor::TcpConnectionPtr conn;
        { std::lock_guard lock(mutex_); conn = msfConn_; }
        if (conn && conn->connected()) conn->forceClose();
    });
}

void MockMsf::sendKickNt(std::int64_t uin, std::string title, std::string info) {
    codec::ProtoWriter w;
    w.signedVarintField(1, uin);
    w.boolField(2, false);
    w.stringFieldAlways(3, info);
    w.stringFieldAlways(4, title);
    auto frame = buildSsoReplyFrame(
        0, "trpc.qq_new_tech.status_svc.StatusService.KickNT", 0, "",
        w.data(), codec::EncryptType::D2Key, login_.issuedD2Key(), std::to_string(uin));
    loop_->runInLoop([this, frame = std::move(frame)]() {
        std::lock_guard lock(mutex_);
        if (msfConn_ && msfConn_->connected()) {
            msfConn_->send(reinterpret_cast<const char*>(frame.data()), frame.size());
        }
    });
}

bool MockMsf::waitForSsoHeartbeat(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    return cv_.wait_for(lock, timeout, [&] {
        return ssoHeartbeatCount_.load(std::memory_order_relaxed) >= 1;
    });
}

bool MockMsf::waitForRejectedRegistration(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    return cv_.wait_for(lock, timeout, [&] {
        return rejectedRegistrations_.load(std::memory_order_relaxed) > 0;
    });
}

void MockMsf::handleMsfFrame(const trantor::TcpConnectionPtr& conn, std::span<const std::uint8_t> frame) {
    auto svc = codec::parseServiceFrame(frame);
    if (!svc) throw std::runtime_error("mock MSF: invalid service frame");
    std::vector<std::uint8_t> plain;
    if (svc->encrypt == codec::EncryptType::None) {
        plain = svc->cipher;
    } else if (svc->encrypt == codec::EncryptType::Empty) {
        plain = crypto::teaDecrypt(svc->cipher, crypto::kZeroTeaKey);
    } else {
        plain = crypto::teaDecrypt(svc->cipher, login_.issuedD2Key());
    }
    if (plain.empty()) throw std::runtime_error("mock MSF: empty SSO frame");

    codec::Reader outer(plain);
    std::span<const std::uint8_t> headSpan;
    std::span<const std::uint8_t> bodySpan;
    if (!outer.pref32Incl(headSpan) || !outer.pref32Incl(bodySpan)) {
        throw std::runtime_error("mock MSF: truncated SSO frame");
    }

    std::int32_t seq = 0;
    std::string cmd;
    if (svc->protocol == codec::ServiceProtocol::Protocol12) {
        codec::Reader hr(headSpan);
        std::int32_t subApp = 0;
        std::int32_t loc = 0;
        std::uint8_t b = 0;
        std::span<const std::uint8_t> zeros;
        std::string tgt;
        if (!hr.i32(seq) || !hr.i32(subApp) || !hr.i32(loc) || !hr.u8(b) ||
            !hr.raw(11, zeros) || !hr.pref32Incl(tgt) || !hr.pref32Incl(cmd)) {
            throw std::runtime_error("mock MSF: truncated protocol 12 header");
        }
    } else {
        seq = svc->sequence;
        codec::Reader hr(headSpan);
        if (!hr.pref32Incl(cmd)) throw std::runtime_error("mock MSF: missing command");
        if (cmd == "Heartbeat.Alive") {
            std::span<const std::uint8_t> cookie, reserve;
            if (hr.pref32Incl(cookie) && hr.pref32Incl(reserve)) {
                codec::ProtoReader fields(reserve);
                std::uint32_t field = 0, wire = 0;
                while (fields.nextField(field, wire)) {
                    if (field == 12 && wire == 2) {
                        std::span<const std::uint8_t> device;
                        if (fields.readBytes(device) && device.size() == 32) {
                            validHeartbeatDevice_.store(true, std::memory_order_relaxed);
                        }
                    } else if (!fields.skipField(wire)) break;
                }
            }
        }
    }

    if (cmd == "Heartbeat.Alive") {
        if (!ignoreHeartbeatAlive_.load(std::memory_order_relaxed)) {
            auto out = buildSsoReplyFrame(seq, cmd, 0, "", bodySpan,
                                          codec::EncryptType::None, login_.issuedD2Key(), "0");
            conn->send(reinterpret_cast<const char*>(out.data()), out.size());
        }
        return;
    }
    if (channel_.observeSso(cmd, *svc, bodySpan)) {
        const auto replyEnc = svc->protocol == codec::ServiceProtocol::Protocol12
                                  ? codec::EncryptType::D2Key
                                  : codec::EncryptType::Empty;
        const std::array<std::uint8_t, 2> okBody{0x55, 0x66};
        auto out = buildSsoReplyFrame(seq, cmd, 0, "", okBody,
                                      replyEnc, login_.issuedD2Key(),
                                      svc->protocol == codec::ServiceProtocol::Protocol12 ? std::to_string(mockUin_) : "0");
        conn->send(reinterpret_cast<const char*>(out.data()), out.size());
        return;
    }
    if (cmd == "wtlogin.trans_emp") {
        const auto reply = login_.transEmpReply(bodySpan, mockUin_);
        if (reply.empty()) return;
        auto out = buildSsoReplyFrame(seq, cmd, 0, "", reply,
                                      codec::EncryptType::Empty, crypto::kZeroTeaKey, "0");
        conn->send(reinterpret_cast<const char*>(out.data()), out.size());
    } else if (cmd == "wtlogin.login") {
        const auto reply = login_.login09Reply(bodySpan);
        channel_.noteLoginReply();
        auto out = buildSsoReplyFrame(seq, cmd, 0, "", reply,
                                      codec::EncryptType::Empty, crypto::kZeroTeaKey, std::to_string(mockUin_));
        conn->send(reinterpret_cast<const char*>(out.data()), out.size());
    } else if (cmd == "trpc.msg.register_proxy.RegisterProxy.SsoInfoSync") {
        channel_.noteRegistration();
        ++infoSyncCount_;
        cv_.notify_all();
        if (closeFirstRegistration_.exchange(false, std::memory_order_relaxed)) {
            conn->forceClose();
            return;
        }
        std::string regMsg;
        {
            std::lock_guard lock(mutex_);
            regMsg = registerMessage_;
        }
        if (regMsg != "register success") {
            ++rejectedRegistrations_;
            cv_.notify_all();
        }
        codec::ProtoWriter resp;
        resp.nestedField(7, [&](codec::ProtoWriter& reg) {
            reg.stringFieldAlways(2, regMsg);
        }, true);
        auto out = buildSsoReplyFrame(seq, cmd, 0, "", resp.data(),
                                      codec::EncryptType::D2Key, login_.issuedD2Key(), std::to_string(mockUin_));
        conn->send(reinterpret_cast<const char*>(out.data()), out.size());
    } else if (cmd == "trpc.qq_new_tech.status_svc.StatusService.SsoHeartBeat") {
        ++ssoHeartbeatCount_;
        cv_.notify_all();
        if (ignoreHeartbeat_.load(std::memory_order_relaxed)) return;
        codec::ProtoWriter resp;
        resp.varintField(3, ssoHeartbeatIntervalResp_.load(std::memory_order_relaxed));
        auto out = buildSsoReplyFrame(seq, cmd, 0, "", resp.data(),
                                      codec::EncryptType::D2Key, login_.issuedD2Key(), std::to_string(mockUin_));
        conn->send(reinterpret_cast<const char*>(out.data()), out.size());
    } else if (cmd == "trpc.qq_new_tech.status_svc.StatusService.UnRegister") {
        ++unregisterCount_;
        codec::ProtoWriter resp;
        resp.stringFieldAlways(2, "unregister success");
        auto out = buildSsoReplyFrame(seq, cmd, 0, "", resp.data(),
                                      codec::EncryptType::D2Key, login_.issuedD2Key(), std::to_string(mockUin_));
        conn->send(reinterpret_cast<const char*>(out.data()), out.size());
    }
}

} // namespace session_lifecycle_test
