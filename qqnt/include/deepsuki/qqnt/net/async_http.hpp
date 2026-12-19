#pragma once

#ifdef DEEPSUKI_QQNT_MODULES
#include "deepsuki/qqnt/net/event_loop_fwd.hpp"
#include <cstddef>
#include <expected>
#include <functional>
#include <string>
#include <unordered_map>
#include "deepsuki/qqnt/net/http.hpp"
import deepsuki.qqnt.net.async_http;
#else
#include "async_http.cppm"
#endif
