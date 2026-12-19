#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
#include <trantor/net/TcpConnection.h>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
import deepsuki.qqnt.net.http_server;
#else
#include "http_server.cppm"
#endif
