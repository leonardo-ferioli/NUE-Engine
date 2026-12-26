// Packed instructions from SSE to SSE4.2, in two halves. Written with src/legacy/x64/recomp/emit_sse_packed_{float,integer}.cpp. Included by x64_context.h, after X64Context and
// x64_memory.h. The shapes of the helpers are those of src/legacy/x64/recomp/lane_ops.h: they work on the low 128 bits, and leave the upper half as it was.
#ifndef NUE_LEGACY_X64_SSE_PACKED_H
#define NUE_LEGACY_X64_SSE_PACKED_H

#include "x64_simd.h"
#include "x64_sse_packed_float.h"
#include "x64_sse_packed_integer.h"

#endif  // NUE_LEGACY_X64_SSE_PACKED_H
