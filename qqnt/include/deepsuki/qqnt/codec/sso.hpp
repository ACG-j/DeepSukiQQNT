#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
// Keep legacy includes ahead of the import while this header is used transitively.
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>
import deepsuki.qqnt.codec.sso;
#else
#include "sso.cppm"
#endif
