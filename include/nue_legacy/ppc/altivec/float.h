// Vector arithmetic on singles, comparisons, conversions, and the mode the vector unit wants from the host. Part of altivec.h. Compile with -ffp-contract=off.
//
//   ppc_vaddfp ...            the host's own operation: the console's result for every number. Which NaN comes out is the host's affair
//   ppc_vmaddfp, ppc_vnmsubfp rounded once. Without a fused instruction (-mfma on x86-64) they are computed in double
//   ppc_exact_v*              the same to the last bit (option exact_single)
//   ppc_vquick_maddfp ...     rounded twice (fused_madd = false)
//   ppc_vmaxfp, ppc_vcmp*, ppc_vrfi*, conversions: always exact
#pragma once
#include "nue_legacy/ppc/altivec/lanes.h"

#include <initializer_list>

#include <x86/fma.h>

namespace nue::legacy::ppc {

// ---- the mode. The vector unit rounds to the nearest whatever FPSCR says, and while VSCR[NJ] is set it takes and gives 0 for denormal numbers; the scalar unit obeys FPSCR
// and computes with them (measured: cell-ppu.s). The host has one control register for both. While it serves the vector unit, the flush bits in fpscr.csr are set, and the
// rounding mode in there stays the guest's: so disableFlushMode() of types.h, which clears them, gives the scalar unit back everything that is its own.
//
// The name matters to the recompiler: it finds out from the text which unit the host serves by the last "FlushMode" (recomp/float.cpp).
[[gnu::noinline, gnu::cold]] inline void ppc_enter_vector_unit(PPCFPSCRRegister& fpscr, uint32_t vscr) {
    using F = PPCFPSCRRegister;
    const uint32_t flush = vscr & kPpcNonJava ? F::kFlushMask : 0;
    const uint32_t mode = (fpscr.csr & ~(F::kRoundMask | F::kFlushMask)) | F::kGuestToHost[F::kNearest] | flush;
    fpscr.csr &= ~F::kFlushMask;
    if (flush || fpscr.csr != mode) fpscr.csr |= F::kFlushMask;         // otherwise both units want the same
    // To the compiler arithmetic has nothing to do with the control register. This holds back what works on registers in the context, as in ppc_write_fpscr.
    __asm__ __volatile__("" : : "r"(&fpscr) : "memory");
    if ((F::getcsr() ^ mode) & (F::kRoundMask | F::kFlushMask)) F::setcsr(mode);
    __asm__ __volatile__("" : : "r"(&fpscr) : "memory");
}
inline void ppc_vectorFlushMode(PPCFPSCRRegister& fpscr, uint32_t vscr) {
    using F = PPCFPSCRRegister;
    // The two ordinary answers at once: the host serves the vector unit, and FPSCR rounds to the nearest. In another mode FPSCR may have been written since.
    if ((fpscr.csr & (F::kFlushMask | F::kRoundMask)) != F::kFlushMask || !(vscr & kPpcNonJava)) [[unlikely]] ppc_enter_vector_unit(fpscr, vscr);
}

// ---- arithmetic
inline PPCVec ppc_vaddfp(PPCVec a, PPCVec b) { return a.f32() + b.f32(); }
inline PPCVec ppc_vsubfp(PPCVec a, PPCVec b) { return a.f32() - b.f32(); }
inline PPCVec ppc_vnegate(PPCVec p) {                                   // after the rounding, as ppc_negate of float.h: a fused instruction with another sign gives another zero
#if defined(__x86_64__) || defined(_M_X64)
    __asm__("" : "+x"(p.v));
#else
    __asm__("" : "+w"(p.v));
#endif
    return p.u32() ^ 0x80000000u;
}

// Two singles as doubles, and back. A product of two singles fits a double.
template <int First> inline PPCLanesF64 ppc_vwide(PPCVec a) { return __builtin_convertvector(__builtin_shufflevector(a.f32(), a.f32(), First, First + 1), PPCLanesF64); }
inline PPCVec ppc_vnarrow(PPCLanesF64 low, PPCLanesF64 high) {
    typedef float Two __attribute__((vector_size(8)));
    return __builtin_shufflevector(__builtin_convertvector(low, Two), __builtin_convertvector(high, Two), 0, 1, 2, 3);
}
// p + b rounded to odd: when the sum does not fit, its last bit is 1, on the side where the sum is. Rounding that to a single is then as good as rounding the sum itself.
inline PPCLanesF64 ppc_vodd_sum(PPCLanesF64 p, PPCLanesF64 b) {
    const PPCLanesF64 s = p + b, z = s - p, rest = (p - (s - z)) + (b - z), zero = {};                      // p + b = s + rest
    const PPCLanesU64 bits = (PPCLanesU64)s, inexact = (PPCLanesU64)(rest < zero) | (PPCLanesU64)(rest > zero);
    const PPCLanesU64 step = 1 - (((PPCLanesU64)rest ^ bits) >> 63 << 1);                                    // away from zero, or -1: towards it
    return (PPCLanesF64)(bits + (step & inexact & ((bits & 1) - 1)));                                        // only an even one moves
}
// a * c + b without a doubt: rounded once, and with NJ 0 for what is denormal before it is rounded, as the console does and x86-64 does not.
[[gnu::noinline, gnu::cold]] inline PPCVec ppc_vmadd_apart(PPCVec a, PPCVec c, PPCVec b, bool flush) {
    PPCLanesF64 sum[2] = {ppc_vodd_sum(ppc_vwide<0>(a) * ppc_vwide<0>(c), ppc_vwide<0>(b)), ppc_vodd_sum(ppc_vwide<2>(a) * ppc_vwide<2>(c), ppc_vwide<2>(b))};
    if (flush)
        for (PPCLanesF64& s : sum) {
            const PPCLanesU64 bits = (PPCLanesU64)s, sign = bits & 0x8000000000000000ull;
            const PPCLanesU64 small = (PPCLanesU64)((bits ^ sign) < 0x3810000000000000ull);                  // 2^-126
            s = (PPCLanesF64)((bits & ~small) | sign);
        }
    return ppc_vnarrow(sum[0], sum[1]);
}
inline PPCVec ppc_vmaddfp(PPCVec a, PPCVec c, PPCVec b) {
#if defined(__FMA__) || defined(__aarch64__) || defined(_M_ARM64)
    return simde_mm_fmadd_ps(a.f(), c.f(), b.f());
#else
    // Two roundings, to double and to single, differ from one when the first ends exactly between two singles. There, and for sums that may be denormal singles, whose
    // halves are elsewhere, the other function does it.
    const PPCLanesF64 low = ppc_vwide<0>(a) * ppc_vwide<0>(c) + ppc_vwide<0>(b), high = ppc_vwide<2>(a) * ppc_vwide<2>(c) + ppc_vwide<2>(b);
    const PPCLanesU32 below = __builtin_shufflevector((PPCLanesU32)low, (PPCLanesU32)high, 0, 2, 4, 6), above = __builtin_shufflevector((PPCLanesU32)low, (PPCLanesU32)high, 1, 3, 5, 7);
    const PPCVec halfway = (below & 0x1FFFFFFFu) == 0x10000000u, small = (above & 0x7FFFFFFFu) - 1 < 0x380FFFFFu;       // 0 is not small
    if (ppc_vany(halfway.v | small.v)) [[unlikely]] return ppc_vmadd_apart(a, c, b, false);
    return ppc_vnarrow(low, high);
#endif
}
inline PPCVec ppc_vnmsubfp(PPCVec a, PPCVec c, PPCVec b) { return ppc_vnegate(ppc_vmaddfp(a, c, -b.f32())); }                  // -(a * c - b)
inline PPCVec ppc_vquick_maddfp(PPCVec a, PPCVec c, PPCVec b) { return a.f32() * c.f32() + b.f32(); }
inline PPCVec ppc_vquick_nmsubfp(PPCVec a, PPCVec c, PPCVec b) { return ppc_vnegate(a.f32() * c.f32() - b.f32()); }

// ---- to the last bit. An invalid operation gives 0x7FC00000; one with NaNs the first of them in the order A, B, C, made quiet, with the sign it has.
inline PPCVec ppc_vis_nan(PPCVec a) { return a.f32() != a.f32(); }
inline PPCVec ppc_vquiet(PPCVec a) { return a.u32() | 0x00400000u; }
[[gnu::noinline, gnu::cold]] inline PPCVec ppc_vnan(PPCVec r, PPCVec a, PPCVec b, PPCVec c) {                // r where it is a number
    PPCVec nan = PPCLanesU32{} + 0x7FC00000u;
    for (const PPCVec& x : {c, b, a}) nan = ppc_vchoose(ppc_vis_nan(x), ppc_vquiet(x), nan);
    return ppc_vchoose(ppc_vis_nan(r), nan, r);
}
inline PPCVec ppc_exact_vaddfp(PPCVec a, PPCVec b) {
    const PPCVec r = ppc_vaddfp(a, b);
    if (ppc_vany(ppc_vis_nan(r))) [[unlikely]] return ppc_vnan(r, a, b, b);
    return r;
}
inline PPCVec ppc_exact_vsubfp(PPCVec a, PPCVec b) {
    const PPCVec r = ppc_vsubfp(a, b);
    if (ppc_vany(ppc_vis_nan(r))) [[unlikely]] return ppc_vnan(r, a, b, b);
    return r;
}
template <bool Negate> inline PPCVec ppc_vexact_madd(uint32_t vscr, PPCVec a, PPCVec c, PPCVec b) {
    const PPCVec d = Negate ? PPCVec(-b.f32()) : b;
    PPCVec r = ppc_vmaddfp(a, c, d);
    const PPCVec nan = ppc_vis_nan(r), edge = (r.u32() & 0x7FFFFFFFu) == 0x00800000u;                        // the smallest single that is not denormal: rounded up to it?
    if (ppc_vany(nan.v | edge.v)) [[unlikely]] {
        r = ppc_vmadd_apart(a, c, d, vscr & kPpcNonJava);
        return ppc_vnan(Negate ? ppc_vnegate(r) : r, a, b, c);
    }
    return Negate ? ppc_vnegate(r) : r;
}
inline PPCVec ppc_exact_vmaddfp(uint32_t vscr, PPCVec a, PPCVec c, PPCVec b) { return ppc_vexact_madd<false>(vscr, a, c, b); }
inline PPCVec ppc_exact_vnmsubfp(uint32_t vscr, PPCVec a, PPCVec c, PPCVec b) { return ppc_vexact_madd<true>(vscr, a, c, b); }

// ---- the greater and the lesser. +0 is greater than -0, and a NaN wins: the first one, made quiet. x86-64 gives its second operand for equal numbers and for a NaN, so
// both orders together have the sign of the zero.
inline PPCVec ppc_vnan_first(PPCVec r, PPCVec a, PPCVec b) {
    const PPCVec nan = ppc_vquiet(ppc_vchoose(ppc_vis_nan(a), a, b));
    return ppc_vchoose(ppc_vis_nan(a).v | ppc_vis_nan(b).v, nan, r);
}
inline PPCVec ppc_vmaxfp(PPCVec a, PPCVec b) {
#if defined(__aarch64__) || defined(_M_ARM64)
    return ppc_vnan_first(vmaxq_f32((float32x4_t)a.v, (float32x4_t)b.v), a, b);
#else
    return ppc_vnan_first(simde_mm_and_ps(simde_mm_max_ps(a.f(), b.f()), simde_mm_max_ps(b.f(), a.f())), a, b);
#endif
}
inline PPCVec ppc_vminfp(PPCVec a, PPCVec b) {
#if defined(__aarch64__) || defined(_M_ARM64)
    return ppc_vnan_first(vminq_f32((float32x4_t)a.v, (float32x4_t)b.v), a, b);
#else
    return ppc_vnan_first(simde_mm_or_ps(simde_mm_min_ps(a.f(), b.f()), simde_mm_min_ps(b.f(), a.f())), a, b);
#endif
}

// ---- comparisons: all ones where they hold, nothing where a NaN is
inline PPCVec ppc_vcmpeqfp(PPCVec a, PPCVec b) { return a.f32() == b.f32(); }
inline PPCVec ppc_vcmpgefp(PPCVec a, PPCVec b) { return a.f32() >= b.f32(); }
inline PPCVec ppc_vcmpgtfp(PPCVec a, PPCVec b) { return a.f32() > b.f32(); }
inline PPCVec ppc_vcmpbfp(PPCVec a, PPCVec b) {                         // the first bit: not a <= b; the second: not a >= -b
    const PPCVec below = a.f32() <= b.f32(), above = a.f32() >= -b.f32();
    return (~below.u32() & 0x80000000u) | (~above.u32() & 0x40000000u);
}

// ---- to a whole number in the same format: the nearest, the next one towards 0, up, down
inline PPCVec ppc_vrfin(PPCVec b) { return simde_mm_round_ps(b.f(), SIMDE_MM_FROUND_TO_NEAREST_INT | SIMDE_MM_FROUND_NO_EXC); }
inline PPCVec ppc_vrfiz(PPCVec b) { return simde_mm_round_ps(b.f(), SIMDE_MM_FROUND_TO_ZERO | SIMDE_MM_FROUND_NO_EXC); }
inline PPCVec ppc_vrfip(PPCVec b) { return simde_mm_round_ps(b.f(), SIMDE_MM_FROUND_TO_POS_INF | SIMDE_MM_FROUND_NO_EXC); }
inline PPCVec ppc_vrfim(PPCVec b) { return simde_mm_round_ps(b.f(), SIMDE_MM_FROUND_TO_NEG_INF | SIMDE_MM_FROUND_NO_EXC); }

// ---- between numbers and integers with N bits behind the point
template <int N> inline constexpr float kPpcVUnits = float(1u << N);
template <int N> inline PPCVec ppc_vcfsx(PPCVec b) { return __builtin_convertvector(b.s32(), PPCLanesF32) * (1.0f / kPpcVUnits<N>); }
template <int N> inline PPCVec ppc_vcfux(PPCVec b) { return __builtin_convertvector(b.u32(), PPCLanesF32) * (1.0f / kPpcVUnits<N>); }
// Cut towards 0. What does not fit becomes the nearest integer that does and sets SAT, a NaN becomes 0 and does not. The product is exact or infinite.
template <int N, class S> inline PPCVec ppc_vctsxs(S& sat, PPCVec b) {
    const PPCLanesF32 x = b.f32() * kPpcVUnits<N>;
    const PPCVec over = x >= 0x1p31f, under = x < -0x1p31f;
    ppc_vsat(sat, PPCVec(over.v | under.v));
#if defined(__aarch64__) || defined(_M_ARM64)
    return vcvtq_s32_f32((float32x4_t)x);
#else
    const PPCVec cut = simde_mm_cvttps_epi32((simde__m128)x), number = x == x;                               // -2^31 for all that does not fit
    return (cut.v ^ over.v) & number.v;
#endif
}
template <int N, class S> inline PPCVec ppc_vctuxs(S& sat, PPCVec b) {
    const PPCLanesF32 x = b.f32() * kPpcVUnits<N>;
    const PPCVec over = x >= 0x1p32f, under = x <= -1.0f;
    ppc_vsat(sat, PPCVec(over.v | under.v));
#if defined(__aarch64__) || defined(_M_ARM64)
    return vcvtq_u32_f32((float32x4_t)x);
#else
    const PPCVec large = x >= 0x1p31f, positive = x > -1.0f;            // not a NaN either
    const PPCVec down = large.u32() & 0x4F000000u;                      // 2^31, which the host's signed conversion has no room for
    const PPCVec cut = simde_mm_cvttps_epi32((simde__m128)(x - down.f32()));
    return ((cut.u32() ^ (large.u32() & 0x80000000u)) & positive.u32()) | over.u32();
#endif
}

}  // namespace nue::legacy::ppc
