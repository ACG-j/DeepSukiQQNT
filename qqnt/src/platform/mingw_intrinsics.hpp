#pragma once

// winnt.h includes x86 intrinsics inside extern "C". Give them the same C++
// linkage as libstdc++'s <random> before any Win32 or Trantor header is read.
#if defined(__MINGW32__) && (defined(__x86_64__) || defined(__i386__))
#include <x86intrin.h>
#endif
