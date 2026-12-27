// What SoftFloat asks every program for (its build/template-FAST_INT64/platform.h): the machine, how to write an inline function, and how the state is kept. Ours, for every
// host of legacy_x64: 64 bits, little-endian, clang or gcc.
#ifndef NUE_LEGACY_X64_SOFTFLOAT_PLATFORM_H
#define NUE_LEGACY_X64_SOFTFLOAT_PLATFORM_H

#define LITTLEENDIAN 1
#define SOFTFLOAT_FAST_INT64 1
#define SOFTFLOAT_FAST_DIV32TO16 1
#define SOFTFLOAT_FAST_DIV64TO32 1
#define INLINE_LEVEL 5
#define INLINE static inline           // C99's plain `inline` leaves no body behind when the compiler does not inline
#define THREAD_LOCAL _Thread_local     // the rounding mode and the flags: guest threads calculate at the same time

#if defined(__GNUC__) || defined(__clang__)
#define SOFTFLOAT_BUILTIN_CLZ 1
#if defined(__SIZEOF_INT128__)
#define SOFTFLOAT_INTRINSIC_INT128 1
#endif
#include "opts-GCC.h"
#endif

#endif  // NUE_LEGACY_X64_SOFTFLOAT_PLATFORM_H
