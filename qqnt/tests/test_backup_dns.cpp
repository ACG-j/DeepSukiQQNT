// Load the C++ standard library outside the MinGW WinSock headers' extern "C" block.
#include <cstdint>

import mcpplibs.mwrap.trantor;

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>


#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <functional>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

import deepsuki.qqnt.msf.address_policy;
import deepsuki.qqnt.msf.msf_client;
import deepsuki.qqnt.net.backup_dns;
import deepsuki.qqnt.net.doh_dns;
import deepsuki.qqnt.net.http;

using namespace deepsuki::qqnt;
using namespace std::chrono_literals;

namespace {

#ifdef _WIN32
using TestSocket = SOCKET;
constexpr TestSocket kInvalidSocket = INVALID_SOCKET;
#else
using TestSocket = int;
constexpr TestSocket kInvalidSocket = -1;
#endif

class MockBackupDns {
public:
    MockBackupDns(bool fakeOnly, bool truncate)
        : fakeOnly_(fakeOnly), truncate_(truncate), socket_(socket(AF_INET, SOCK_DGRAM, 0)) {}
    ~MockBackupDns() {
        worker_.request_stop();
        if (worker_.joinable()) worker_.join();
        if (socket_ == kInvalidSocket) return;
#ifdef _WIN32
        closesocket(socket_);
#else
        close(socket_);
#endif
    }

    bool start(unsigned short port) {
        REQUIRE(socket_ != kInvalidSocket);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(port);
        if (bind(socket_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
#ifdef _WIN32
            const int error = WSAGetLastError();
            REQUIRE(error == WSAEADDRINUSE);
#else
            const int error = errno;
            REQUIRE(error == EADDRINUSE);
#endif
            return false;
        }
        worker_ = std::jthread([this](std::stop_token token) {
            while (!token.stop_requested()) {
                fd_set readable;
                FD_ZERO(&readable);
                FD_SET(socket_, &readable);
                timeval wait{0, 50000};
#ifdef _WIN32
                if (select(0, &readable, nullptr, nullptr, &wait) <= 0) continue;
#else
                if (select(socket_ + 1, &readable, nullptr, nullptr, &wait) <= 0) continue;
#endif
                reply();
            }
        });
        return true;
    }

    std::atomic<int> queries{0};

    std::string responseFor(std::string_view packet, bool overTcp) const {
        if (packet.size() < 17) return {};
        std::size_t end = 12;
        while (end < packet.size() && packet[end]) {
            end += 1 + static_cast<unsigned char>(packet[end]);
        }
        if (end + 5 > packet.size()) return {};
        const bool truncated = truncate_ && !overTcp;
        const bool isA = !truncated && packet[end + 1] == 0 && packet[end + 2] == 1;
        std::string response(packet.substr(0, end + 5));
        response[2] = static_cast<char>(truncated ? 0x83 : 0x81);
        response[3] = static_cast<char>(0x80);
        response[6] = response[8] = response[9] = response[10] = response[11] = 0;
        response[7] = isA ? 1 : 0;
        if (isA) {
            const std::array<unsigned char, 16> record{
                0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 30, 0, 4,
                static_cast<unsigned char>(fakeOnly_ ? 198 : 127),
                static_cast<unsigned char>(fakeOnly_ ? 18 : 0), 0, 1
            };
            response.append(reinterpret_cast<const char*>(record.data()), record.size());
        }
        return response;
    }

private:
#ifdef _WIN32
    using SocketLength = int;
#else
    using SocketLength = socklen_t;
#endif
    void reply() {
        sockaddr_in peer{};
        auto peerLen = static_cast<SocketLength>(sizeof(peer));
        std::array<char, 512> packet{};
        const auto n = recvfrom(socket_, packet.data(), static_cast<int>(packet.size()), 0,
                                reinterpret_cast<sockaddr*>(&peer), &peerLen);
        if (n <= 0) return;
        const auto response = responseFor({packet.data(), static_cast<std::size_t>(n)}, false);
        if (response.empty()) return;
        ++queries;
        sendto(socket_, response.data(), static_cast<int>(response.size()), 0,
               reinterpret_cast<sockaddr*>(&peer), peerLen);
    }
    bool fakeOnly_;
    bool truncate_;
    TestSocket socket_;
    std::jthread worker_;
};

} // namespace

TEST_CASE("MSF limits backup DNS to eligible direct hostnames", "[msf][dns]") {
    using msf::detail::planAddresses;
    const msf::MsfOptions defaults;
    const auto builtIn = planAddresses(defaults.host, defaults.port, {}, 0, {});
    REQUIRE(builtIn);
    CHECK(builtIn->usingPublicBackup);
    CHECK(builtIn->backupDnsServers == "223.5.5.5,119.29.29.29");
    REQUIRE(builtIn->backupDohEndpoints.size() == 4);
    for (const auto& url : builtIn->backupDohEndpoints) {
        const auto parsed = net::parseSimpleUrl(url);
        REQUIRE(parsed);
        CHECK(parsed->scheme == "https");
        CHECK_FALSE(trantor::InetAddress(parsed->host, parsed->port,
                                         parsed->host.find(':') != std::string::npos).isUnspecified());
    }

    const auto customBackup = planAddresses(defaults.host, defaults.port, {}, 0, "127.0.0.1:53");
    REQUIRE(customBackup);
    CHECK_FALSE(customBackup->usingPublicBackup);
    CHECK(customBackup->backupDohEndpoints.empty());

    const auto custom = planAddresses("msf.example.test", 8080, {}, 0, {});
    REQUIRE(custom);
    CHECK(custom->backupDnsServers.empty());
    CHECK(custom->backupDohEndpoints.empty());
    for (const auto* host : {"intranet", "LOCALHOST", "msf.LocalHost", "msf.LOCAL", "127.0.0.1"}) {
        const auto local = planAddresses(host, 8080, {}, 0, "127.0.0.1:53");
        REQUIRE(local);
        CHECK(local->backupDnsServers.empty());
        CHECK(local->backupDohEndpoints.empty());
    }
    auto proxy = planAddresses(defaults.host, defaults.port, "proxy.example.test", 3128, "127.0.0.1:53");
    REQUIRE(proxy);
    CHECK(proxy->backupDnsServers.empty());
    CHECK(proxy->backupDohEndpoints.empty());
    CHECK_FALSE(proxy->appendAddresses({trantor::InetAddress("198.18.0.1", 80)}, false));
    REQUIRE(proxy->candidates.size() == 1);
    CHECK(proxy->candidates.front().toPort() == 3128);
    CHECK_FALSE(planAddresses("bad host", 8080, {}, 0, {}));
    CHECK_FALSE(planAddresses(defaults.host, defaults.port, "proxy.example.test", 0, {}));
}

TEST_CASE("MSF filters DNS candidates by source and preserves IPv4-first order", "[msf][dns]") {
    using trantor::InetAddress;
    const std::vector<InetAddress> answers{
        InetAddress("2001:db8::1", 80, true), InetAddress("198.19.0.1", 80),
        InetAddress("127.0.0.1", 80), InetAddress("192.0.2.2", 80),
        InetAddress("192.0.2.1", 80), InetAddress("192.0.2.2", 443)};
    const msf::MsfOptions defaults;
    auto plan = msf::detail::planAddresses(defaults.host, defaults.port, {}, 0, {});
    REQUIRE(plan);
    auto system = *plan;
    CHECK(system.appendAddresses(answers, false));
    REQUIRE(system.candidates.size() == 4);
    CHECK(system.candidates.front().toIp() == "127.0.0.1");

    CHECK(plan->appendAddresses(answers, true));
    REQUIRE(plan->candidates.size() == 3);
    CHECK(plan->candidates[0].toIp() == "192.0.2.2");
    CHECK(plan->candidates[1].toIp() == "192.0.2.1");
    CHECK(plan->candidates[2].isIpV6());
    for (const auto& candidate : plan->candidates) CHECK(candidate.toPort() == defaults.port);
}

TEST_CASE("MsfClient uses numeric backup DNS when system DNS cannot resolve the endpoint",
          "[msf][dns]") {
    const int scenario = GENERATE(0, 1, 2);
    const bool fakeOnly = scenario == 1;
    const bool truncate = scenario == 2;
    trantor::EventLoopThread thread("msf-dns-test");
    thread.run();
    auto* loop = thread.getLoop();
    MockBackupDns dns(fakeOnly, truncate);
    std::atomic<int> tcpQueries{0};
    // Trantor aborts on bind failure. Reserve TCP first, then try the same UDP port.
    std::optional<trantor::TcpServer> dnsTcp;
    for (int attempt = 0; attempt < 4; ++attempt) {
        dnsTcp.emplace(loop, trantor::InetAddress("127.0.0.1", 0), "MockDnsTcp", true, false);
        if (dns.start(dnsTcp->address().toPort())) break;
        dnsTcp->stop();
        dnsTcp.reset();
    }
    REQUIRE(dnsTcp.has_value());
    const auto dnsPort = dnsTcp->address().toPort();
    dnsTcp->setRecvMessageCallback([&](const trantor::TcpConnectionPtr& conn, trantor::MsgBuffer* buf) {
        while (buf->readableBytes() >= 2) {
            const auto length = static_cast<std::size_t>(
                (static_cast<unsigned char>(buf->peek()[0]) << 8) |
                static_cast<unsigned char>(buf->peek()[1]));
            if (buf->readableBytes() < length + 2) return;
            const auto response = dns.responseFor({buf->peek() + 2, length}, true);
            buf->retrieve(length + 2);
            if (response.empty()) continue;
            std::string reply{static_cast<char>(response.size() >> 8), static_cast<char>(response.size() & 255)};
            reply += response;
            ++tcpQueries;
            conn->send(reply);
        }
    });

    trantor::TcpServer msfServer(loop, trantor::InetAddress("127.0.0.1", 0), "MockMsf", true, false);
    std::promise<void> started;
    auto startedFuture = started.get_future();
    loop->runInLoop([&] { dnsTcp->start(); msfServer.start(); started.set_value(); });
    startedFuture.wait();

    {
        std::promise<std::string> ready;
        auto result = ready.get_future();
        msf::MsfClient client(loop);
        msf::MsfOptions opts;
        opts.host = "msf.example.test";
        opts.port = msfServer.address().toPort();
        opts.backupDnsServers = "127.0.0.1:" + std::to_string(dnsPort);
        client.start(opts, [&](std::string error) { ready.set_value(std::move(error)); });
        REQUIRE(result.wait_for(5s) == std::future_status::ready);
        const auto error = result.get();
        INFO(error);
        CHECK(dns.queries.load() > 0);
        CHECK((tcpQueries.load() > 0) == truncate);
        if (fakeOnly) {
            CHECK(error.find("backup DNS: only returned fake-IPs") != std::string::npos);
        } else {
            CHECK(error.empty());
        }
    }
    std::promise<void> stopped;
    auto stoppedFuture = stopped.get_future();
    loop->runInLoop([&] { dnsTcp->stop(); msfServer.stop(); stopped.set_value(); });
    stoppedFuture.wait();
}

TEST_CASE("DoH DNS wire codec encodes queries and parses A/AAAA responses safely", "[msf][dns][doh]") {
    const auto queryA = net::encodeDnsQuery("msfwifi.3g.qq.com", net::kDnsTypeA);
    REQUIRE(queryA);
    REQUIRE(queryA->size() == 12 + 19 + 4);
    CHECK(static_cast<unsigned char>((*queryA)[0]) == 0);
    CHECK(static_cast<unsigned char>((*queryA)[1]) == 0);
    CHECK(static_cast<unsigned char>((*queryA)[2]) == 0x01);
    CHECK(static_cast<unsigned char>((*queryA)[5]) == 1);
    CHECK(static_cast<unsigned char>((*queryA)[queryA->size() - 3]) == net::kDnsTypeA);
    CHECK_FALSE(net::encodeDnsQuery("", net::kDnsTypeA));
    CHECK_FALSE(net::encodeDnsQuery("bad..example", net::kDnsTypeA));
    CHECK_FALSE(net::encodeDnsQuery(std::string(64, 'a') + ".test", net::kDnsTypeA));
    CHECK_FALSE(net::encodeDnsQuery("msfwifi.3g.qq.com", 16));

    // Build a response with CNAME + compressed A + compressed AAAA.
    std::string response = *queryA;
    response[2] = static_cast<char>(0x81);
    response[3] = static_cast<char>(0x80);
    response[7] = 3;
    const std::string cname{
        static_cast<char>(0xc0), 0x0c, 0, 5, 0, 1, 0, 0, 0, 60, 0, 5, 3, 'c', 'd', 'n', 0};
    const std::string recA{
        static_cast<char>(0xc0), 0x0c, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 42, 81, static_cast<char>(184), 82};
    const std::string recAAAA{
        static_cast<char>(0xc0), 0x0c, 0, 28, 0, 1, 0, 0, 0, 60, 0, 16,
        0x20, 0x01, 0x0d, static_cast<char>(0xb8), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    response += cname + recA + recAAAA;

    const auto decoded = net::decodeDnsResponse(response);
    REQUIRE(decoded);
    REQUIRE(decoded->size() == 2);
    CHECK((*decoded)[0].toIp() == "42.81.184.82");
    CHECK((*decoded)[1].isIpV6());
    CHECK((*decoded)[1].toIp() == "2001:db8::1");

    // Reject non-zero TXID, non-response QR, non-zero RCODE, truncated record, and pointer loop.
    auto badTxid = response;
    badTxid[1] = 1;
    CHECK_FALSE(net::decodeDnsResponse(badTxid));
    auto badQr = response;
    badQr[2] = 0x01;
    CHECK_FALSE(net::decodeDnsResponse(badQr));
    auto badRcode = response;
    badRcode[3] = static_cast<char>(0x83);
    CHECK_FALSE(net::decodeDnsResponse(badRcode));
    CHECK_FALSE(net::decodeDnsResponse(std::string_view(response).substr(0, response.size() - 4)));

    std::string loopPacket(12, '\0');
    loopPacket[2] = static_cast<char>(0x81);
    loopPacket[5] = 1;
    loopPacket.push_back(static_cast<char>(0xc0));
    loopPacket.push_back(static_cast<char>(0x0c));
    loopPacket.append(4, '\0');
    CHECK_FALSE(net::decodeDnsResponse(loopPacket));
}

TEST_CASE("resolveWithDoh rejects hostname and non-HTTPS endpoints", "[msf][dns][doh]") {
    trantor::EventLoopThread thread("doh-validation-test");
    thread.run();
    auto* loop = thread.getLoop();
    for (const auto* url : {
             "http://223.5.5.5/dns-query",
             "https://dns.alidns.com/dns-query",
             "https://0.0.0.0/dns-query",
         }) {
        std::promise<net::DnsResult> done;
        auto fut = done.get_future();
        net::resolveWithDoh(loop, "msfwifi.3g.qq.com", url,
                            [&](net::DnsResult r) { done.set_value(std::move(r)); });
        REQUIRE(fut.wait_for(2s) == std::future_status::ready);
        CHECK_FALSE(fut.get().has_value());
    }
}
