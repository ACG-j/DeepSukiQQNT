#include "session_mock_channel.hpp"

#include "deepsuki/qqnt/json.hpp"
#include <trantor/net/EventLoop.h>

#include <utility>

using namespace deepsuki::qqnt;

namespace session_lifecycle_test {

std::string MockChannel::signBody(const nlohmann::json& request) const {
    const bool earlyA2 = earlyA2Enabled_.load(std::memory_order_relaxed) &&
        request.is_object() && request.value("cmd", "") == "wtlogin.login";
    return earlyA2
        ? R"({"value":{"sign":"aabb","token":"","extra":"5a5a"},"channel_requests":[{"id":103,"cmd":"trpc.o3.ecdh_access.EcdhAccess.SsoSecureA2Establish","data":"0102"},{"id":104,"cmd":"trpc.o3.report.Report.SsoReport","data":"aa55"}]})"
        : mockChannelEnabled_.load(std::memory_order_relaxed)
        ? R"({"value":{"sign":"aabb","token":"","extra":"5a5a"},"channel_requests":[]})"
        : R"({"value":{"sign":"","token":"","extra":"5a5a"}})";
}

void MockChannel::handleHttp(const trantor::TcpConnectionPtr& conn, std::string_view requestLine,
                             const nlohmann::json& request, std::uint64_t expectedUin) {
    if (!mockChannelEnabled_.load(std::memory_order_relaxed)) {
        const std::string body = R"({"error":"unsupported"})";
        conn->send("HTTP/1.1 404 Not Found\r\nContent-Type: application/json\r\n"
                   "Content-Length: " + std::to_string(body.size()) +
                   "\r\nConnection: close\r\n\r\n" + body);
        conn->shutdown();
        return;
    }
    std::string body = R"({"ok":true,"requests":[]})";
    if (requestLine.rfind("POST /channel/session ", 0) == 0 && request.is_object()) {
        const std::string uin = request.value("uin", "0");
        if (uin == "0" && !sentPreChannelReq_.exchange(true)) {
            body = R"({"ok":true,"requests":[{"id":101,"cmd":"trpc.o3.report.Report.SsoReport","data":"0102"}]})";
        } else if (uin != "0" && !sentPostChannelReq_.exchange(true)) {
            postChannelUinMatched_.store(uin == std::to_string(expectedUin), std::memory_order_relaxed);
            body = R"({"ok":true,"requests":[{"id":102,"cmd":"trpc.o3.ecdh_access.EcdhAccess.SsoEstablishShareKey","data":"0304"}]})";
        }
    } else if (requestLine.rfind("POST /channel/complete ", 0) == 0 && request.is_object()) {
        const auto reqId = request.value<std::uint64_t>("id", 0);
        const bool ok = request.value("ok", false);
        if (reqId == 101 && ok) preChannelCompleted_.store(true, std::memory_order_relaxed);
        if (reqId == 102 && ok) {
            body = R"({"ok":true,"requests":[{"id":105,"cmd":"trpc.o3.ecdh_access.EcdhAccess.SsoSecureAccess","data":"0506"}]})";
        }
        if (reqId == 105 && ok) postChannelCompleted_.store(true, std::memory_order_relaxed);
        if (reqId == 103 && ok) earlyA2Completed_.store(true, std::memory_order_relaxed);
        if (reqId == 104 && ok) {
            auto reply = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                         "Content-Length: " + std::to_string(body.size()) +
                         "\r\nConnection: close\r\n\r\n" + body;
            // The loop owns the timer; the callback retains no fixture reference.
            loop_->runAfter(0.2, [completed = earlyReportCompleted_, conn, reply = std::move(reply)] {
                completed->store(true, std::memory_order_relaxed);
                conn->send(reply);
                conn->shutdown();
            });
            return;
        }
        cv_.notify_all();
    } else if (requestLine.rfind("POST /channel/close ", 0) == 0) {
        channelClosed_.store(true, std::memory_order_relaxed);
        cv_.notify_all();
    }
    conn->send("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
               "Content-Length: " + std::to_string(body.size()) +
               "\r\nConnection: close\r\n\r\n" + body);
    conn->shutdown();
}

bool MockChannel::observeSso(std::string_view cmd, const codec::ServiceFrame& svc,
                            std::span<const std::uint8_t> bodySpan) {
    if (cmd == "trpc.o3.report.Report.SsoReport" ||
        cmd == "trpc.o3.ecdh_access.EcdhAccess.SsoEstablishShareKey" ||
        cmd == "trpc.o3.ecdh_access.EcdhAccess.SsoSecureA2Establish" ||
        cmd == "trpc.o3.ecdh_access.EcdhAccess.SsoSecureAccess") {
        if (cmd == "trpc.o3.report.Report.SsoReport" &&
            svc.protocol == codec::ServiceProtocol::Protocol13 &&
            svc.encrypt == codec::EncryptType::Empty) {
            preChannelSsoOk_.store(true, std::memory_order_relaxed);
        } else if (cmd == "trpc.o3.ecdh_access.EcdhAccess.SsoEstablishShareKey" &&
                   svc.protocol == codec::ServiceProtocol::Protocol12 &&
                   svc.encrypt == codec::EncryptType::D2Key) {
            postChannelSsoOk_.store(true, std::memory_order_relaxed);
        }
        if (cmd == "trpc.o3.ecdh_access.EcdhAccess.SsoSecureA2Establish") {
            earlyA2Authenticated_.store(loginResponseSent_ &&
                svc.protocol == codec::ServiceProtocol::Protocol12 &&
                svc.encrypt == codec::EncryptType::D2Key, std::memory_order_relaxed);
        }
        if (cmd == "trpc.o3.report.Report.SsoReport" && bodySpan.size() == 2 &&
            bodySpan[0] == 0xaa && bodySpan[1] == 0x55) {
            earlyReportAuthenticated_.store(loginResponseSent_ &&
                svc.protocol == codec::ServiceProtocol::Protocol12 &&
                svc.encrypt == codec::EncryptType::D2Key, std::memory_order_relaxed);
        }
        return true;
    }
    return false;
}

void MockChannel::noteRegistration() {
    const bool earlyPending = earlyA2Enabled_.load(std::memory_order_relaxed) &&
        (!earlyA2Completed_.load(std::memory_order_relaxed) ||
         !earlyReportCompleted_->load(std::memory_order_relaxed));
    const bool secureAccessPending = sentPostChannelReq_.load(std::memory_order_relaxed) &&
        !postChannelCompleted_.load(std::memory_order_relaxed);
    if (earlyPending || secureAccessPending) {
        registerBeforeSecurityComplete_.store(true, std::memory_order_relaxed);
    }
}

} // namespace session_lifecycle_test
