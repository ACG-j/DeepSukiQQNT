#include "session_mock_qsign.hpp"

#include "deepsuki/qqnt/json.hpp"
#include <trantor/net/TcpConnection.h>

#include <string>

#include "session_mock_channel.hpp"

namespace session_lifecycle_test {

MockQSign::MockQSign(trantor::EventLoop* loop, MockChannel& channel)
    : channel_(channel), server_(loop, trantor::InetAddress("127.0.0.1", 0), "MockQSign", true, false) {}

void MockQSign::start(std::uint64_t uin) {
    server_.setRecvMessageCallback(
        [this, uin](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
            if (hangSign_.load(std::memory_order_relaxed)) {
                buf->retrieveAll();
                return;
            }
            const auto s = std::string(buf->peek(), buf->readableBytes());
            buf->retrieveAll();
            if (requireSignKey_.load(std::memory_order_relaxed) &&
                s.find("Authorization: Bearer session-fixture-key\r\n") == std::string::npos) {
                const std::string body = R"({"error":"unauthorized"})";
                conn->send("HTTP/1.1 401 Unauthorized\r\nContent-Length: " + std::to_string(body.size()) +
                           "\r\nConnection: close\r\n\r\n" + body);
                conn->shutdown();
                return;
            }
            const auto headerEnd = s.find("\r\n\r\n");
            const auto firstCrLf = s.find("\r\n");
            const std::string requestLine = firstCrLf == std::string::npos ? "" : s.substr(0, firstCrLf);
            const nlohmann::json request =
                headerEnd != std::string::npos
                    ? nlohmann::json::parse(s.substr(headerEnd + 4), nullptr, false)
                    : nlohmann::json();

            if (requestLine.rfind("POST /channel/", 0) == 0) {
                channel_.handleHttp(conn, requestLine, request, uin);
                return;
            }

            if (request.is_object() && request.value("cmd", "") == "wtlogin.trans_emp" &&
                request.value("uin", "") == "0" &&
                request.value("machine_id", "") == "000102030405060708090a0b0c0d0e0f" &&
                request.contains("src") && request["src"].is_string() &&
                !request["src"].get<std::string>().empty()) {
                validQrSign_.store(true, std::memory_order_relaxed);
            }
            const std::string body = channel_.signBody(request);
            conn->send("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                       "Content-Length: " + std::to_string(body.size()) +
                       "\r\nConnection: close\r\n\r\n" + body);
            conn->shutdown();
        });
    server_.start();
    port_ = server_.address().toPort();
}

} // namespace session_lifecycle_test
