#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
// Keep legacy includes ahead of the import while this header is used transitively.
#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
import deepsuki.qqnt.crypto.secp192k1;
#else
#include "secp192k1.cppm"
#endif
