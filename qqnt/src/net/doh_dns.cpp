module;
#ifdef _WIN32
#include <cstdint> // Load the C++ runtime declarations before winnt.h opens extern "C".
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netinet/in.h>
#endif

module deepsuki.qqnt.net.doh_dns;
import std;
import deepsuki.qqnt.net.backup_dns;
import deepsuki.qqnt.net.http;
import deepsuki.qqnt.net.http_response_reader;
import mcpplibs.mwrap.trantor;

namespace deepsuki::qqnt::net {
namespace {

constexpr std::size_t kMaxDnsPacketSize = 65535;
constexpr std::size_t kDnsHeaderSize = 12;
constexpr std::uint16_t kDnsClassIn = 1;
constexpr int kMaxCompressionJumps = 16;
constexpr double kDohTimeoutSeconds = 2.5;

std::uint16_t readBe16(std::string_view data, std::size_t offset) {
    const auto hi = static_cast<std::uint16_t>(static_cast<unsigned char>(data[offset]));
    const auto lo = static_cast<std::uint16_t>(static_cast<unsigned char>(data[offset + 1]));
    return static_cast<std::uint16_t>((hi << 8) | lo);
}

void appendBe16(std::string& out, std::uint16_t value) {
    out.push_back(static_cast<char>((value >> 8) & 0xff));
    out.push_back(static_cast<char>(value & 0xff));
}

bool skipDnsName(std::string_view packet, std::size_t& offset) {
    std::size_t pos = offset;
    std::size_t afterFirstJump = 0;
    bool jumped = false;
    int jumps = 0;
    while (pos < packet.size()) {
        const auto len = static_cast<unsigned char>(packet[pos]);
        if (len == 0) {
            offset = jumped ? afterFirstJump : pos + 1;
            return true;
        }
        if ((len & 0xc0) == 0xc0) {
            if (pos + 1 >= packet.size() || ++jumps > kMaxCompressionJumps) return false;
            const auto target = static_cast<std::size_t>(((len & 0x3f) << 8) |
                                                         static_cast<unsigned char>(packet[pos + 1]));
            if (target >= pos || target < kDnsHeaderSize) return false;
            if (!jumped) {
                afterFirstJump = pos + 2;
                jumped = true;
            }
            pos = target;
            continue;
        }
        if ((len & 0xc0) != 0) return false;
        if (pos + 1 + len > packet.size()) return false;
        pos += 1 + len;
    }
    return false;
}

std::string formatHostHeader(const ParsedEndpointUrl& endpoint) {
    const auto host = endpoint.host.find(':') == std::string::npos
                          ? endpoint.host
                          : "[" + endpoint.host + "]";
    return endpoint.port == 443 ? host : host + ":" + std::to_string(endpoint.port);
}

trantor::TLSPolicyPtr makeDohTlsPolicy(const std::string& host) {
    auto policy = trantor::TLSPolicy::defaultClientPolicy(host);
#ifndef _WIN32
    // mcpp-built OpenSSL defaults to /usr/local/ssl, which is absent on most distros.
    const auto* envFile = std::getenv("SSL_CERT_FILE");
    const auto* envDir = std::getenv("SSL_CERT_DIR");
    const bool hasEnv = (envFile && *envFile) || (envDir && *envDir);
    if (!hasEnv) {
        std::error_code ec;
        const bool hasOpenSslDefault =
            std::filesystem::exists("/usr/local/ssl/cert.pem", ec) ||
            std::filesystem::exists("/usr/local/ssl/certs", ec);
        if (!hasOpenSslDefault) {
            constexpr std::array<std::string_view, 5> kSystemCaBundles{
                "/etc/ssl/certs/ca-certificates.crt",
                "/etc/pki/tls/certs/ca-bundle.crt",
                "/etc/ssl/ca-bundle.pem",
                "/etc/ssl/cert.pem",
                "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",
            };
            for (const auto path : kSystemCaBundles) {
                if (std::filesystem::is_regular_file(path, ec)) {
                    policy->setCaPath(std::string(path));
                    break;
                }
            }
        }
    }
#endif
    return policy;
}

class DohQuery : public std::enable_shared_from_this<DohQuery> {
public:
    DohQuery(trantor::EventLoop* loop, trantor::InetAddress server, ParsedEndpointUrl endpoint,
             std::string wireQuery, std::function<void(DnsResult)> callback)
        : loop_(loop), server_(server), endpoint_(std::move(endpoint)),
          wireQuery_(std::move(wireQuery)), callback_(std::move(callback)) {}

    void start() {
        selfGuard_ = shared_from_this();
        auto weak = weak_from_this();
        timer_ = loop_->runAfter(kDohTimeoutSeconds, [weak] {
            if (auto active = weak.lock()) active->finish(std::unexpected("DoH query timed out"));
        });
        client_ = std::make_shared<trantor::TcpClient>(loop_, server_, "doh");
        client_->enableSSL(makeDohTlsPolicy(endpoint_.host));
        client_->setConnectionCallback([weak](const trantor::TcpConnectionPtr& conn) {
            auto self = weak.lock();
            if (!self || self->settled_) return;
            if (!conn || !conn->connected()) {
                self->onBytes(nullptr);
                return;
            }
            if (!self->requestSent_) {
                self->requestSent_ = true;
                const std::string path = self->endpoint_.path.empty() ? "/dns-query" : self->endpoint_.path;
                std::string req;
                req.reserve(192 + self->wireQuery_.size());
                req += "POST " + path + " HTTP/1.1\r\n";
                req += "Host: " + formatHostHeader(self->endpoint_) + "\r\n";
                req += "Content-Type: application/dns-message\r\n";
                req += "Accept: application/dns-message\r\n";
                req += "Accept-Encoding: identity\r\n";
                req += "Connection: close\r\n";
                req += "Content-Length: " + std::to_string(self->wireQuery_.size()) + "\r\n\r\n";
                req += self->wireQuery_;
                conn->send(req);
            }
        });
        client_->setConnectionErrorCallback([weak] {
            if (auto self = weak.lock(); self && !self->settled_) {
                self->finish(std::unexpected("DoH connection failed"));
            }
        });
        client_->setMessageCallback([weak](const trantor::TcpConnectionPtr&, trantor::MsgBuffer* buf) {
            if (auto self = weak.lock()) self->onBytes(buf);
        });
        client_->connect();
    }

private:
    void onBytes(trantor::MsgBuffer* buf) {
        if (settled_) {
            if (buf) buf->retrieveAll();
            return;
        }
        std::string chunk;
        if (buf) {
            chunk.assign(buf->peek(), buf->readableBytes());
            buf->retrieveAll();
        }
        auto result = reader_.feed(chunk, !buf);
        if (!result) {
            finish(std::unexpected(std::move(result.error())));
            return;
        }
        if (!*result) return;
        if ((*result)->status != 200) {
            finish(std::unexpected("DoH HTTP status " + std::to_string((*result)->status)));
            return;
        }
        finish(decodeDnsResponse((*result)->body));
    }

    void finish(DnsResult result) {
        if (settled_) return;
        settled_ = true;
        if (timer_ != trantor::InvalidTimerId) {
            loop_->invalidateTimer(std::exchange(timer_, trantor::InvalidTimerId));
        }
        if (client_) {
            auto old = std::move(client_);
            old->stop();
            old->disconnect();
            loop_->queueInLoop([old = std::move(old)] {});
        }
        loop_->queueInLoop([cb = std::move(callback_), result = std::move(result)]() mutable {
            if (cb) cb(std::move(result));
        });
        selfGuard_.reset();
    }

    trantor::EventLoop* loop_;
    trantor::InetAddress server_;
    ParsedEndpointUrl endpoint_;
    std::string wireQuery_;
    std::function<void(DnsResult)> callback_;
    detail::HttpResponseReader reader_{kMaxDnsPacketSize, false};
    std::shared_ptr<DohQuery> selfGuard_;
    std::shared_ptr<trantor::TcpClient> client_;
    trantor::TimerId timer_{trantor::InvalidTimerId};
    bool requestSent_{false};
    bool settled_{false};
};

struct DohBatch {
    std::vector<trantor::InetAddress> ipv4;
    std::vector<trantor::InetAddress> ipv6;
    std::string firstError;
    int successes{0};
    int remaining{2};
    std::function<void(DnsResult)> callback;

    void onOne(bool isV6, DnsResult result) {
        if (result) {
            ++successes;
            auto& target = isV6 ? ipv6 : ipv4;
            target.insert(target.end(), result->begin(), result->end());
        } else if (firstError.empty()) {
            firstError = std::move(result.error());
        }
        if (--remaining != 0) return;
        if (successes == 0) {
            callback(std::unexpected(firstError.empty() ? "DoH query failed" : firstError));
            return;
        }
        ipv4.insert(ipv4.end(), ipv6.begin(), ipv6.end());
        callback(std::move(ipv4));
    }
};

} // namespace

std::expected<std::string, std::string> encodeDnsQuery(std::string_view host, std::uint16_t qtype) {
    while (host.ends_with('.')) host.remove_suffix(1);
    if (host.empty() || host.size() > 253) {
        return std::unexpected("invalid DNS hostname length");
    }
    if (qtype != kDnsTypeA && qtype != kDnsTypeAAAA) {
        return std::unexpected("unsupported DNS query type");
    }

    std::string packet;
    packet.reserve(kDnsHeaderSize + host.size() + 6);
    // TXID=0 (RFC 8484), flags=RD(0x0100), QDCOUNT=1, ANCOUNT=NSCOUNT=ARCOUNT=0.
    appendBe16(packet, 0);
    appendBe16(packet, 0x0100);
    appendBe16(packet, 1);
    appendBe16(packet, 0);
    appendBe16(packet, 0);
    appendBe16(packet, 0);

    std::size_t start = 0;
    while (start < host.size()) {
        const auto dot = host.find('.', start);
        const auto end = dot == std::string_view::npos ? host.size() : dot;
        const auto len = end - start;
        if (len == 0 || len > 63) {
            return std::unexpected("invalid DNS label length");
        }
        packet.push_back(static_cast<char>(len));
        packet.append(host.substr(start, len));
        if (dot == std::string_view::npos) break;
        start = dot + 1;
    }
    packet.push_back('\0');
    appendBe16(packet, qtype);
    appendBe16(packet, kDnsClassIn);
    return packet;
}

DnsResult decodeDnsResponse(std::string_view packet) {
    if (packet.size() < kDnsHeaderSize || packet.size() > kMaxDnsPacketSize) {
        return std::unexpected("invalid DNS response size");
    }
    if (readBe16(packet, 0) != 0) {
        return std::unexpected("DNS response transaction ID mismatch");
    }
    const auto flags = readBe16(packet, 2);
    if ((flags & 0x8000) == 0) {
        return std::unexpected("DNS packet is not a response");
    }
    const auto rcode = flags & 0x000f;
    if (rcode != 0) {
        return std::unexpected("DNS error code " + std::to_string(rcode));
    }

    const auto qdCount = readBe16(packet, 4);
    const auto anCount = readBe16(packet, 6);
    std::size_t offset = kDnsHeaderSize;
    for (std::uint16_t i = 0; i < qdCount; ++i) {
        if (!skipDnsName(packet, offset) || offset + 4 > packet.size()) {
            return std::unexpected("malformed DNS question section");
        }
        offset += 4;
    }

    std::vector<trantor::InetAddress> addresses;
    for (std::uint16_t i = 0; i < anCount; ++i) {
        if (!skipDnsName(packet, offset) || offset + 10 > packet.size()) {
            return std::unexpected("malformed DNS answer section");
        }
        const auto type = readBe16(packet, offset);
        const auto klass = readBe16(packet, offset + 2);
        const auto rdLength = readBe16(packet, offset + 8);
        offset += 10;
        if (offset + rdLength > packet.size()) {
            return std::unexpected("truncated DNS answer record");
        }
        if (klass == kDnsClassIn && type == kDnsTypeA && rdLength == 4) {
            sockaddr_in addr{};
            addr.sin_family = AF_INET;
            std::memcpy(&addr.sin_addr, packet.data() + offset, 4);
            addresses.emplace_back(addr);
        } else if (klass == kDnsClassIn && type == kDnsTypeAAAA && rdLength == 16) {
            sockaddr_in6 addr{};
            addr.sin6_family = AF_INET6;
            std::memcpy(&addr.sin6_addr, packet.data() + offset, 16);
            addresses.emplace_back(addr);
        }
        offset += rdLength;
    }
    return addresses;
}

void resolveWithDoh(trantor::EventLoop* loop, std::string host, std::string endpointUrl,
                    std::function<void(DnsResult)> callback) {
    auto failLater = [loop, callback = std::move(callback)](std::string error) mutable {
        loop->queueInLoop([cb = std::move(callback), error = std::move(error)]() mutable {
            if (cb) cb(std::unexpected(std::move(error)));
        });
    };
    const auto endpoint = parseSimpleUrl(endpointUrl);
    if (!endpoint || endpoint->scheme != "https") {
        failLater("DoH endpoint must be an https URL");
        return;
    }
    const bool ipv6 = endpoint->host.find(':') != std::string::npos;
    const trantor::InetAddress server(endpoint->host, endpoint->port, ipv6);
    const std::string ip = server.toIp();
    if (server.isUnspecified() || ip.empty() || ip == "0.0.0.0" || ip == "::" || ip == "0:0:0:0:0:0:0:0") {
        failLater("DoH endpoint must use a numeric IP address");
        return;
    }
    auto queryA = encodeDnsQuery(host, kDnsTypeA);
    auto queryAAAA = encodeDnsQuery(host, kDnsTypeAAAA);
    if (!queryA) {
        failLater(std::move(queryA.error()));
        return;
    }
    if (!queryAAAA) {
        failLater(std::move(queryAAAA.error()));
        return;
    }

    auto batch = std::make_shared<DohBatch>();
    batch->callback = std::move(callback);
    std::make_shared<DohQuery>(loop, server, *endpoint, std::move(*queryA),
                               [batch](DnsResult r) { batch->onOne(false, std::move(r)); })
        ->start();
    std::make_shared<DohQuery>(loop, server, *endpoint, std::move(*queryAAAA),
                               [batch](DnsResult r) { batch->onOne(true, std::move(r)); })
        ->start();
}

} // namespace deepsuki::qqnt::net
