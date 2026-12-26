// Packed float and double instructions (x64_sse_packed.h). Package x64-emit-sse-float: the beginning.
#ifndef NUE_LEGACY_X64_SSE_PACKED_FLOAT_H
#define NUE_LEGACY_X64_SSE_PACKED_FLOAT_H

#include "x64_simd.h"

X64_INLINE void x64_andps(V256& d, const V256& s) { x64_set_i(d, simde_mm_and_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_andnps(V256& d, const V256& s) { x64_set_i(d, simde_mm_andnot_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_orps(V256& d, const V256& s) { x64_set_i(d, simde_mm_or_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_xorps(V256& d, const V256& s) { x64_set_i(d, simde_mm_xor_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_addps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_add_ps(x64_ps(d), x64_ps(s))); }
template <uint8_t imm> X64_INLINE void x64_shufps(V256& d, const V256& s) {
    const uint32_t r[4] = {d.u[imm & 3], d.u[imm >> 2 & 3], s.u[imm >> 4 & 3], s.u[imm >> 6 & 3]};
    std::memcpy(d.u, r, sizeof r);
}

#endif  // NUE_LEGACY_X64_SSE_PACKED_FLOAT_H
