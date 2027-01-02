module;
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

export module deepsuki.qqnt.msf.address_policy;

import mcpplibs.mwrap.trantor;

export namespace deepsuki::qqnt::msf::detail {

// Owned by one connection attempt. Resolution, timers and dialing stay in MsfClient.
struct AddressPlan {
    std::string host;
    std::uint16_t port{};
    bool useProxy{};
    std::string backupDnsServers;
    std::vector<std::string> backupDohEndpoints;
    bool usingPublicBackup{};
    std::vector<trantor::InetAddress> candidates;

    // Preserve resolver order within each family. Report filtered fake IPs for diagnostics.
    [[nodiscard]] bool appendAddresses(const std::vector<trantor::InetAddress>& addresses,
                                       bool usingBackupDns);
};

[[nodiscard]] std::optional<AddressPlan> planAddresses(
    const std::string& host, std::uint16_t port,
    const std::string& proxyHost, std::uint16_t proxyPort,
    const std::string& backupDnsServers);

} // namespace deepsuki::qqnt::msf::detail
