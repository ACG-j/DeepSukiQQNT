module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

export module deepsuki.qqnt.net.doh_dns;

import deepsuki.qqnt.net.backup_dns;
import mcpplibs.mwrap.trantor;

export namespace deepsuki::qqnt::net {

constexpr std::uint16_t kDnsTypeA = 1;
constexpr std::uint16_t kDnsTypeAAAA = 28;

// Build an RFC 1035 wire-format DNS query with TXID=0 (per RFC 8484).
[[nodiscard]] std::expected<std::string, std::string> encodeDnsQuery(
    std::string_view host, std::uint16_t qtype);

// Parse A/AAAA records from an RFC 1035 wire-format DNS response with TXID=0.
[[nodiscard]] DnsResult decodeDnsResponse(std::string_view packet);

// Query a numeric-IP HTTPS DoH endpoint (RFC 8484 POST) without invoking system DNS
// or following redirects. Sends A and AAAA in parallel and merges usable records.
void resolveWithDoh(trantor::EventLoop* loop, std::string host, std::string endpointUrl,
                    std::function<void(DnsResult)> callback);

} // namespace deepsuki::qqnt::net
