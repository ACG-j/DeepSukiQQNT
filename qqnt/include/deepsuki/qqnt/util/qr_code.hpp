#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
// Keep legacy includes ahead of the import while this header is used transitively.
#include <cstddef>
#include <cstdint>
#include <span>
#include <expected>
#include <string>
#include <string_view>
#include <vector>
import deepsuki.qqnt.util.qr_code;
#else
#include "qr_code.cppm"
#endif
