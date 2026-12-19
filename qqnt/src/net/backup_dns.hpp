#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <expected>
#include <functional>
#include <string>
#include <vector>
#include <trantor/net/InetAddress.h>
import deepsuki.qqnt.net.backup_dns;
#else
#include "backup_dns.cppm"
#endif
