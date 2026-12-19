#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
#include <trantor/net/TcpConnection.h>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
import deepsuki.qqnt.net.websocket;
#else
#include "websocket.cppm"
#endif
