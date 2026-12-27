// Single precision by the host's vector unit. Part of ops.h; its namespace is `fast`. Needs the state of host_mode.h; compile with -ffp-contract=off.
//
// In that state the host cuts off as the SPU does and takes denormal numbers for 0, so for ordinary numbers its result is the SPU's. What is left to do:
//   a zero       may have a sign, and a denormal result may still be there: every result with an exponent of 0 becomes +0;
//   an exponent  of 255 is an infinity or a NaN to the host. An operand that has it makes the result one, and a result that should have it comes out as the host's largest
//                number. So a look at the result finds both, and the exact form does those again. In programs they are rare: overflows, and 1 / 0.
// The result is the exact one in every case.
#pragma once
#include "nue_legacy/cell_spu/ops/float_exact.h"

#include <x86/fma.h>

namespace nue::legacy::cell_spu {

// The compiler does not know the host's state: with operands that it knows it would compute the result itself, rounded to the nearest. This hides one of them.
template <class Lanes> inline Lanes spu_hidden(Lanes v) {
#if defined(__x86_64__) || defined(_M_X64)
    __asm__("" : "+x"(v));
#else
    __asm__("" : "+w"(v));
#endif
    return v;
}

namespace fast {
inline bool spu_out_of_range(SPULanesF32 r) { return spu_any((SPULanesU32)((SPULanesS32)((SPULanesU32)r & kSpuLargest) > 0x7F7FFFFE)); }
inline SPURegister spu_tidy(SPULanesF32 r) {
    const SPULanesU32 bits = (SPULanesU32)r;
    return spu_from(bits & (SPULanesU32)((SPULanesS32)(bits & kSpuLargest) > 0x007FFFFF));
}

inline SPURegister spu_fa(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesF32 r = spu_hidden(spu_f32(ra)) + spu_f32(rb);
    if (spu_out_of_range(r)) [[unlikely]] return exact::spu_fa(ra, rb);
    return spu_tidy(r);
}
inline SPURegister spu_fs(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesF32 r = spu_hidden(spu_f32(ra)) - spu_f32(rb);
    if (spu_out_of_range(r)) [[unlikely]] return exact::spu_fs(ra, rb);
    return spu_tidy(r);
}
inline SPURegister spu_fm(const SPURegister& ra, const SPURegister& rb) {
    const SPULanesF32 r = spu_hidden(spu_f32(ra)) * spu_f32(rb);
    if (spu_out_of_range(r)) [[unlikely]] return exact::spu_fm(ra, rb);
    return spu_tidy(r);
}

// a * b + c, cut once. Without a fused instruction it goes through double: the product fits, the sum is cut to 53 bits and then to 24, and what is cut twice in the same
// direction is cut as if it were once.
template <int First> inline SPULanesF64 spu_wide(SPULanesF32 v) { return __builtin_convertvector(__builtin_shufflevector(v, v, First, First + 1), SPULanesF64); }
inline SPULanesF32 spu_fused(SPULanesF32 a, SPULanesF32 b, SPULanesF32 c) {
#if defined(__FMA__) || defined(__aarch64__) || defined(_M_ARM64)
    return (SPULanesF32)simde_mm_fmadd_ps((simde__m128)spu_hidden(a), (simde__m128)b, (simde__m128)c);
#else
    typedef float Two __attribute__((vector_size(8)));
    a = spu_hidden(a), b = spu_hidden(b), c = spu_hidden(c);
    const SPULanesF64 low = spu_wide<0>(a) * spu_wide<0>(b) + spu_wide<0>(c), high = spu_wide<2>(a) * spu_wide<2>(b) + spu_wide<2>(c);
    return __builtin_shufflevector(__builtin_convertvector(low, Two), __builtin_convertvector(high, Two), 0, 1, 2, 3);
#endif
}
inline SPULanesF32 spu_turned(const SPURegister& r) { return (SPULanesF32)(spu_u32(r) ^ kSpuSign); }                                   // the other sign

inline SPURegister spu_fma(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    const SPULanesF32 r = spu_fused(spu_f32(ra), spu_f32(rb), spu_f32(rc));
    if (spu_out_of_range(r)) [[unlikely]] return exact::spu_fma(ra, rb, rc);
    return spu_tidy(r);
}
inline SPURegister spu_fms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    const SPULanesF32 r = spu_fused(spu_f32(ra), spu_f32(rb), spu_turned(rc));
    if (spu_out_of_range(r)) [[unlikely]] return exact::spu_fms(ra, rb, rc);
    return spu_tidy(r);
}
inline SPURegister spu_fnms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    const SPULanesF32 r = spu_fused(spu_turned(ra), spu_f32(rb), spu_f32(rc));
    if (spu_out_of_range(r)) [[unlikely]] return exact::spu_fnms(ra, rb, rc);
    return spu_tidy(r);
}
}  // namespace fast

}  // namespace nue::legacy::cell_spu
