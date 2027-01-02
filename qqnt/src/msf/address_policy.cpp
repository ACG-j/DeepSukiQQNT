module;

module deepsuki.qqnt.msf.address_policy;
import std;

import mcpplibs.mwrap.trantor;

namespace deepsuki::qqnt::msf::detail {
namespace {

bool isZeroAddress(const trantor::InetAddress& address) {
    const std::string ip = address.toIp();
    return ip.empty() || ip == "0.0.0.0" || ip == "::" || ip == "0:0:0:0:0:0:0:0";
}

// Benchmark and proxy fake-IP ranges that must not be dialled directly as real QQ endpoints.
bool isFakeIp(const trantor::InetAddress& address) {
    const std::string ip = address.toIp();
    if (!address.isIpV6()) {
        return ip.starts_with("198.18.") || ip.starts_with("198.19.");
    }
    return ip.starts_with("2001:2:") || ip.starts_with("fdfe:dcba:9876:");
}

// A public resolver must not redirect the built-in QQ endpoint to a private
// or local target. Private addresses remain valid for custom DNS and MSF hosts.
bool isPublicAddress(const trantor::InetAddress& address) {
    const auto bytes = address.toIpNetEndian();
    if (address.isIpV6()) {
        // IPv6 global unicast only (also excludes IPv4-mapped and ULA addresses).
        return bytes.size() == 16 && (static_cast<unsigned char>(bytes[0]) & 0xe0) == 0x20;
    }
    if (bytes.size() != 4) return false;
    const auto a = static_cast<unsigned char>(bytes[0]);
    const auto b = static_cast<unsigned char>(bytes[1]);
    return a != 0 && a != 10 && a != 127 && a < 224 &&
           !(a == 100 && b >= 64 && b <= 127) &&
           !(a == 169 && b == 254) && !(a == 172 && b >= 16 && b <= 31) &&
           !(a == 192 && b == 168);
}

bool isLocalHostname(std::string_view host) {
    std::string lower;
    lower.reserve(host.size());
    for (const unsigned char ch : host) {
        lower.push_back(static_cast<char>(std::tolower(ch)));
    }
    if (lower == "localhost" || lower.ends_with(".localhost") || lower.ends_with(".local")) {
        return true;
    }
    return lower.find('.') == std::string::npos;
}

// Do not send custom endpoints to public DNS: they may be internal names.
constexpr std::string_view kPublicMsfHost = "msfwifi.3g.qq.com";
constexpr std::string_view kBackupDnsServers = "223.5.5.5,119.29.29.29";
// Numeric-IP DoH fallback (RFC 8484) when port 53 is hijacked (e.g. fake-IP TUN) or blocked.
constexpr std::array<std::string_view, 4> kBackupDohEndpoints{
    "https://223.5.5.5/dns-query",
    "https://1.12.12.12/dns-query",
    "https://223.6.6.6/dns-query",
    "https://120.53.53.53/dns-query",
};

bool validEndpoint(const std::string& host, std::uint16_t port) {
    return !host.empty() && port != 0 && host.find_first_of("\r\n \t/?#&@") == std::string::npos;
}

} // namespace

std::optional<AddressPlan> planAddresses(
    const std::string& host, std::uint16_t port,
    const std::string& proxyHost, std::uint16_t proxyPort,
    const std::string& backupDnsServers) {
    if (!validEndpoint(host, port) || (!proxyHost.empty() && !validEndpoint(proxyHost, proxyPort))) {
        return std::nullopt;
    }

    AddressPlan plan;
    plan.useProxy = !proxyHost.empty();
    plan.host = plan.useProxy ? proxyHost : host;
    plan.port = plan.useProxy ? proxyPort : port;
    const trantor::InetAddress numeric(plan.host, plan.port, plan.host.find(':') != std::string::npos);
    if (!numeric.isUnspecified()) {
        if (isZeroAddress(numeric)) return std::nullopt;
        plan.candidates.push_back(numeric);
        return plan;
    }
    if (!plan.useProxy && !isLocalHostname(plan.host)) {
        plan.backupDnsServers = backupDnsServers;
        if (plan.backupDnsServers.empty() && plan.host == kPublicMsfHost) {
            plan.backupDnsServers = kBackupDnsServers;
            plan.backupDohEndpoints.assign(kBackupDohEndpoints.begin(), kBackupDohEndpoints.end());
            plan.usingPublicBackup = true;
        }
    }
    return plan;
}

bool AddressPlan::appendAddresses(const std::vector<trantor::InetAddress>& addresses,
                                  bool usingBackupDns) {
    bool sawFakeIp = false;
    std::unordered_set<std::string> seen;
    for (bool ipv6 : {false, true}) {
        for (const auto& address : addresses) {
            if (address.isUnspecified() || isZeroAddress(address) || address.isIpV6() != ipv6) continue;
            if (!useProxy && isFakeIp(address)) {
                sawFakeIp = true;
                continue;
            }
            if (usingBackupDns && usingPublicBackup && !isPublicAddress(address)) continue;
            auto ip = address.toIp();
            if (seen.insert(ip).second) candidates.emplace_back(ip, port, ipv6);
        }
    }
    return sawFakeIp;
}

} // namespace deepsuki::qqnt::msf::detail
