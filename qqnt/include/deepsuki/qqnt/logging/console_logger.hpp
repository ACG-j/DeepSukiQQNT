#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
// Keep legacy includes ahead of the import while this header is used transitively.
#include <cstdint>
#include <iosfwd>
#include <mutex>
#include <string>
#include <string_view>
import deepsuki.qqnt.logging.console_logger;
#else
#include "deepsuki/qqnt/logging/event_log.hpp"
#include "console_logger.cppm"
#endif
