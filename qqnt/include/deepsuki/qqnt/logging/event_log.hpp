#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
// Keep legacy includes ahead of the import while this header is used transitively.
#include <nlohmann/json.hpp>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string_view>
import deepsuki.qqnt.logging.event_log;
#else
#include "event_log.cppm"
#endif
