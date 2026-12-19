#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
// Keep legacy includes ahead of the import while this header is used transitively.
#include <array>
#include <cstdint>
#include <expected>
#include <string>
import deepsuki.qqnt.device_identity;
#else
#include "device_identity.cppm"
#endif
