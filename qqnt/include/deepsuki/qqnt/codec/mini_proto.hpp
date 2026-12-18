#pragma once

// Include last in legacy units: GCC can redeclare standard types if headers follow import std.
#ifdef DEEPSUKI_QQNT_MODULES
import deepsuki.qqnt.codec.mini_proto;
#else
#include "mini_proto.cppm"
#endif
