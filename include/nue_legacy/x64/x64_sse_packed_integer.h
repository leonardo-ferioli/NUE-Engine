// Packed integer instructions (x64_sse_packed.h). Package x64-emit-sse-integer: the beginning.
#ifndef NUE_LEGACY_X64_SSE_PACKED_INTEGER_H
#define NUE_LEGACY_X64_SSE_PACKED_INTEGER_H

#include "x64_simd.h"

X64_INLINE void x64_pand(V256& d, const V256& s) { x64_set_i(d, simde_mm_and_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pandn(V256& d, const V256& s) { x64_set_i(d, simde_mm_andnot_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_por(V256& d, const V256& s) { x64_set_i(d, simde_mm_or_si128(x64_i(d), x64_i(s))); }
X64_INLINE void x64_pxor(V256& d, const V256& s) { x64_set_i(d, simde_mm_xor_si128(x64_i(d), x64_i(s))); }
template <uint8_t imm> X64_INLINE void x64_pshufd(V256& d, const V256& s) { x64_set_i(d, simde_mm_shuffle_epi32(x64_i(s), imm)); }
template <uint8_t imm> X64_INLINE void x64_palignr(V256& d, const V256& s) { x64_set_i(d, simde_mm_alignr_epi8(x64_i(d), x64_i(s), imm)); }
X64_INLINE void x64_pslld(V256& d, const V256& s) { x64_set_i(d, simde_mm_sll_epi32(x64_i(d), x64_i(s))); }          // the count is the low 64 bits; past 31 gives 0
template <uint8_t imm> X64_INLINE void x64_pslld_imm(V256& d) { x64_set_i(d, simde_mm_slli_epi32(x64_i(d), imm)); }
template <uint8_t imm> X64_INLINE void x64_psrldq(V256& d) { x64_set_i(d, simde_mm_srli_si128(x64_i(d), imm)); }

#endif  // NUE_LEGACY_X64_SSE_PACKED_INTEGER_H
