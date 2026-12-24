module;
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <expected>
#include <functional>
#include <string>
#include <vector>

export module deepsuki.qqnt.net.backup_dns;

import mcpplibs.mwrap.trantor;

export namespace deepsuki::qqnt::net {

using DnsResult = std::expected<std::vector<trantor::InetAddress>, std::string>;

// Numeric c-ares server list; this query never resolves a DNS server hostname.
void resolveWithBackupDns(trantor::EventLoop* loop, std::string host, std::string servers,
                          std::function<void(DnsResult)> callback);

} // namespace deepsuki::qqnt::net
