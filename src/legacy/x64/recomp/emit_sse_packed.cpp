// nue_x64_recomp, family "sse_packed": packed instructions from SSE to SSE4.2, in two halves that share nothing but this file and the register helpers of x64_simd.h.
//   emit_sse_packed_float.cpp      x64_sse_packed_float.h      addps, shufpd, cvtdq2ps, roundps ...       package x64-emit-sse-float
//   emit_sse_packed_integer.cpp    x64_sse_packed_integer.h    paddb, pshufd, pmovsxbw, ptest ...         package x64-emit-sse-integer
#include "packed.h"

namespace nue::x64recomp {

void register_sse_packed(Registry& r) {
    register_sse_packed_float(r);
    register_sse_packed_integer(r);
}

}  // namespace nue::x64recomp
