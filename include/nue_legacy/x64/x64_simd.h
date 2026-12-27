// The low 128 bits of a V256 as a value of the vector instructions, and back: what the helpers of the SSE and AVX families are written with. simde gives the processor's own
// instruction on x86-64 and NEON on ARM64 (MIT, one copy in the tree: src/legacy/x360/third_party/simde). Included by the headers of those families.
//
//   X64_INLINE void x64_paddb(V256& d, const V256& s) { x64_set_i(d, simde_mm_add_epi8(x64_i(d), x64_i(s))); }          the upper half of d is left alone
#ifndef NUE_LEGACY_X64_SIMD_H
#define NUE_LEGACY_X64_SIMD_H

#include <cmath>                      // before simde: its headers ask for std::isnan, and with Microsoft's library do not include what has it
#include <x86/sse4.2.h>

X64_INLINE simde__m128i x64_i(const V256& v) { return simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(v.b)); }
X64_INLINE simde__m128 x64_ps(const V256& v) { return simde_mm_loadu_ps(v.f); }
X64_INLINE simde__m128d x64_pd(const V256& v) { return simde_mm_loadu_pd(v.d); }
X64_INLINE void x64_set_i(V256& d, simde__m128i r) { simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(d.b), r); }
X64_INLINE void x64_set_ps(V256& d, simde__m128 r) { simde_mm_storeu_ps(d.f, r); }
X64_INLINE void x64_set_pd(V256& d, simde__m128d r) { simde_mm_storeu_pd(d.d, r); }

#endif  // NUE_LEGACY_X64_SIMD_H
