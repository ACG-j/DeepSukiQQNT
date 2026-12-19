module;
#include <cstdint>
#include <string>

export module deepsuki.qqnt.msf.msf_options;

export namespace deepsuki::qqnt::msf {

// Value-only MSF endpoint settings shared by the client and higher-level SSO
// configuration. Keeping this separate avoids making SSO types depend on the
// MSF implementation interface.
struct MsfOptions {
    std::string host{"msfwifi.3g.qq.com"};
    std::uint16_t port{8080};
    std::string proxyHost;  // empty = direct connection
    std::uint16_t proxyPort{0};
    // Empty uses built-in resolvers only for the default public MSF hostname.
    std::string backupDnsServers;
};

} // namespace deepsuki::qqnt::msf
