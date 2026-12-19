#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>
import deepsuki.qqnt.net.resource_loader;
#else
#include "resource_loader.cppm"
#endif
