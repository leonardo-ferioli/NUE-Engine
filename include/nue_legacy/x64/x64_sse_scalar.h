// Scalar float and double instructions of SSE to SSE4.1, the compares that set flags, conversions, and the moves between registers and memory. Written with
// src/legacy/x64/recomp/emit_sse_scalar.cpp; what is covered and where it differs from the processor: src/legacy/x64/recomp/notes/sse_scalar.md.
// Included by x64_context.h, after X64Context, x64_memory.h and x64_flags.h.
//
// A register is read and written as 16 bytes also where the instruction computes 4 or 8 of them. A narrow store and then a wide load of the same place is slow,
// and the compiler keeps a value in its own registers from one instruction to the next only if it is written and read in one size.
//
// The host's rounding mode is the guest's (x64::apply_mxcsr), so C++ arithmetic already rounds as MXCSR says. Which of two NaNs comes out of a sum is up to the
// compiler and the host.
#ifndef NUE_LEGACY_X64_SSE_SCALAR_H
#define NUE_LEGACY_X64_SSE_SCALAR_H

#include "x64_simd.h"

#include <cfloat>
#include <limits>

#if defined(SIMDE_X86_SSE2_NATIVE) && defined(SIMDE_ARCH_AMD64)
#define X64_SCALAR_X86 1              // conversions to integers are the processor's own: simde's are not, on Windows
#elif defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
#define X64_SCALAR_ARM64 1            // roots and rounding in one lane: simde does all four, and rounds doubles that end in .5 away from zero
#endif

X64_INLINE float x64_low_float(const V256& v) { return simde_mm_cvtss_f32(x64_ps(v)); }
X64_INLINE double x64_low_double(const V256& v) { return simde_mm_cvtsd_f64(x64_pd(v)); }
X64_INLINE void x64_set_low(V256& d, float r) { x64_set_ps(d, simde_mm_move_ss(x64_ps(d), simde_mm_set_ss(r))); }             // the rest of d stays
X64_INLINE void x64_set_low(V256& d, double r) { x64_set_pd(d, simde_mm_move_sd(x64_pd(d), simde_mm_set_sd(r))); }

// ---------------------------------------------------------------------------------------------------- arithmetic
X64_INLINE void x64_addss(V256& d, const V256& s) { x64_set_low(d, x64_low_float(d) + x64_low_float(s)); }
X64_INLINE void x64_subss(V256& d, const V256& s) { x64_set_low(d, x64_low_float(d) - x64_low_float(s)); }
X64_INLINE void x64_mulss(V256& d, const V256& s) { x64_set_low(d, x64_low_float(d) * x64_low_float(s)); }
X64_INLINE void x64_divss(V256& d, const V256& s) { x64_set_low(d, x64_low_float(d) / x64_low_float(s)); }
X64_INLINE void x64_addsd(V256& d, const V256& s) { x64_set_low(d, x64_low_double(d) + x64_low_double(s)); }
X64_INLINE void x64_subsd(V256& d, const V256& s) { x64_set_low(d, x64_low_double(d) - x64_low_double(s)); }
X64_INLINE void x64_mulsd(V256& d, const V256& s) { x64_set_low(d, x64_low_double(d) * x64_low_double(s)); }
X64_INLINE void x64_divsd(V256& d, const V256& s) { x64_set_low(d, x64_low_double(d) / x64_low_double(s)); }

// Not the minimum and maximum of IEEE 754: the second operand wins when either is a NaN and when both are zeros, whatever their signs.
template <class F> X64_INLINE F x64_lesser(F a, F b) { return a < b ? a : b; }
template <class F> X64_INLINE F x64_greater(F a, F b) { return a > b ? a : b; }
X64_INLINE void x64_minss(V256& d, const V256& s) { x64_set_low(d, x64_lesser(x64_low_float(d), x64_low_float(s))); }
X64_INLINE void x64_maxss(V256& d, const V256& s) { x64_set_low(d, x64_greater(x64_low_float(d), x64_low_float(s))); }
X64_INLINE void x64_minsd(V256& d, const V256& s) { x64_set_low(d, x64_lesser(x64_low_double(d), x64_low_double(s))); }
X64_INLINE void x64_maxsd(V256& d, const V256& s) { x64_set_low(d, x64_greater(x64_low_double(d), x64_low_double(s))); }

// Not std::sqrt, which sets errno for a negative number: a branch and a call into the library after every root.
#if defined(X64_SCALAR_ARM64)
X64_INLINE float x64_sqrt(float v) { float r; __asm__("fsqrt %s0, %s1" : "=w"(r) : "w"(v)); return r; }
X64_INLINE double x64_sqrt(double v) { double r; __asm__("fsqrt %d0, %d1" : "=w"(r) : "w"(v)); return r; }
#else
X64_INLINE float x64_sqrt(float v) { return simde_mm_cvtss_f32(simde_mm_sqrt_ss(simde_mm_set_ss(v))); }
X64_INLINE double x64_sqrt(double v) { const simde__m128d x = simde_mm_set_sd(v); return simde_mm_cvtsd_f64(simde_mm_sqrt_sd(x, x)); }
#endif
X64_INLINE void x64_sqrtss(V256& d, const V256& s) { x64_set_low(d, x64_sqrt(x64_low_float(s))); }
X64_INLINE void x64_sqrtsd(V256& d, const V256& s) { x64_set_low(d, x64_sqrt(x64_low_double(s))); }

// The estimates of rcpss and rsqrtss, for the packed forms too. Processors answer from tables of their own, to about 12 bits; here it is the float nearest to
// 1/v and 1/sqrt(v), the same on every host. As on the processor a subnormal operand counts as zero, and a reciprocal that would be subnormal is zero.
X64_INLINE float x64_reciprocal(float v) {
    if (std::fabs(v) < FLT_MIN) return std::copysign(std::numeric_limits<float>::infinity(), v);
    const float r = 1.0f / v;
    return std::fabs(r) < FLT_MIN ? std::copysign(0.0f, v) : r;
}
// Rounding twice, to double and to float, does not change the result for any float: checked for all mantissas of an even and of an odd exponent.
X64_INLINE float x64_reciprocal_root(float v) {
    if (std::fabs(v) < FLT_MIN) return std::copysign(std::numeric_limits<float>::infinity(), v);
    return static_cast<float>(1.0 / x64_sqrt(static_cast<double>(v)));
}
X64_INLINE void x64_rcpss(V256& d, const V256& s) { x64_set_low(d, x64_reciprocal(x64_low_float(s))); }
X64_INLINE void x64_rsqrtss(V256& d, const V256& s) { x64_set_low(d, x64_reciprocal_root(x64_low_float(s))); }

// ---------------------------------------------------------------------------------------------------- rounding to a whole number
// imm: bits 0 and 1 are nearest (halves to even), down, up, toward zero; bit 2 takes the mode of MXCSR instead; bit 3 is about a flag nobody keeps.
#if defined(X64_SCALAR_ARM64)
X64_INLINE float x64_round_even(float v) { float r; __asm__("frintn %s0, %s1" : "=w"(r) : "w"(v)); return r; }
X64_INLINE double x64_round_even(double v) { double r; __asm__("frintn %d0, %d1" : "=w"(r) : "w"(v)); return r; }
template <uint8_t imm, class F> X64_INLINE F x64_round(F v) {
    if constexpr ((imm & 4) != 0) return std::nearbyint(v);
    else if constexpr ((imm & 3) == 1) return std::floor(v);
    else if constexpr ((imm & 3) == 2) return std::ceil(v);
    else if constexpr ((imm & 3) == 3) return std::trunc(v);
    else return x64_round_even(v);
}
template <uint8_t imm> X64_INLINE void x64_roundss(V256& d, const V256& s) { x64_set_low(d, x64_round<imm>(x64_low_float(s))); }
template <uint8_t imm> X64_INLINE void x64_roundsd(V256& d, const V256& s) { x64_set_low(d, x64_round<imm>(x64_low_double(s))); }
#else
template <uint8_t imm> inline constexpr int x64_round_mode = (imm & 4) != 0 ? 4 | (imm & 8) : imm & 11;                      // simde does not know 5, 6 and 7
template <uint8_t imm> X64_INLINE void x64_roundss(V256& d, const V256& s) { x64_set_ps(d, simde_mm_round_ss(x64_ps(d), x64_ps(s), x64_round_mode<imm>)); }
template <uint8_t imm> X64_INLINE void x64_roundsd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_round_sd(x64_pd(d), x64_pd(s), x64_round_mode<imm>)); }
#endif

// ---------------------------------------------------------------------------------------------------- compares
// The relations of cmpss, cmpps and the others: equal, less, less or equal, unordered; from 4 on their opposites; from 8 on equal or unordered, not greater or
// equal, not greater, never; from 12 on the opposites of those. VEX forms have 32: the fifth bit only says for which NaNs an exception is raised.
template <uint8_t predicate, class F> X64_INLINE bool x64_relation(F a, F b) {
    constexpr unsigned kind = predicate & 11;
    bool r = false;
    if constexpr (kind == 0) r = a == b;
    else if constexpr (kind == 1) r = a < b;
    else if constexpr (kind == 2) r = a <= b;
    else if constexpr (kind == 3) r = a != a || b != b;
    else if constexpr (kind == 8) r = !(a < b) && !(a > b);
    else if constexpr (kind == 9) r = !(a >= b);
    else if constexpr (kind == 10) r = !(a > b);
    return (predicate & 4) != 0 ? !r : r;
}
template <uint8_t predicate> X64_INLINE void x64_vcmpss(V256& d, const V256& s) {
    x64_set_low(d, x64_relation<predicate>(x64_low_float(d), x64_low_float(s)) ? __builtin_bit_cast(float, ~uint32_t(0)) : 0.0f);
}
template <uint8_t predicate> X64_INLINE void x64_vcmpsd(V256& d, const V256& s) {
    x64_set_low(d, x64_relation<predicate>(x64_low_double(d), x64_low_double(s)) ? __builtin_bit_cast(double, ~uint64_t(0)) : 0.0);
}
template <uint8_t imm> X64_INLINE void x64_cmpss(V256& d, const V256& s) { x64_vcmpss<uint8_t(imm & 7)>(d, s); }           // a legacy form looks at three bits
template <uint8_t imm> X64_INLINE void x64_cmpsd(V256& d, const V256& s) { x64_vcmpsd<uint8_t(imm & 7)>(d, s); }

// Unordered: ZF, PF and CF. The processor's two pairs, comiss and ucomiss, differ in the exceptions they raise.
template <class F> X64_INLINE void x64_compare_flags(X64Context& c, F a, F b, uint32_t live) {
    if (live & X64_F_CF) c.cf = !(a >= b);
    if (live & X64_F_ZF) c.zf = !(a < b) && !(a > b);
    if (live & X64_F_PF) c.pf = a != a || b != b;
    if (live & X64_F_OF) c.of = 0;
    if (live & X64_F_SF) c.sf = 0;
    if (live & X64_F_AF) c.af = 0;
}
X64_INLINE void x64_comiss(X64Context& c, const V256& a, const V256& b, uint32_t live) { x64_compare_flags(c, x64_low_float(a), x64_low_float(b), live); }
X64_INLINE void x64_comisd(X64Context& c, const V256& a, const V256& b, uint32_t live) { x64_compare_flags(c, x64_low_double(a), x64_low_double(b), live); }

// ---------------------------------------------------------------------------------------------------- conversions
X64_INLINE void x64_cvtss2sd(V256& d, const V256& s) { x64_set_low(d, static_cast<double>(x64_low_float(s))); }
X64_INLINE void x64_cvtsd2ss(V256& d, const V256& s) { x64_set_low(d, static_cast<float>(x64_low_double(s))); }
template <class S> X64_INLINE void x64_cvtsi2ss(V256& d, S v) { static_assert(std::is_signed_v<S>); x64_set_low(d, static_cast<float>(v)); }
template <class S> X64_INLINE void x64_cvtsi2sd(V256& d, S v) { static_assert(std::is_signed_v<S>); x64_set_low(d, static_cast<double>(v)); }

// Toward zero, U being uint32_t or uint64_t: the smallest negative number stands for a NaN and for what does not fit. A cast alone is undefined there.
template <class U, class F> X64_INLINE U x64_to_integer(F v) {
    constexpr U smallest = U(U(1) << (sizeof(U) * 8 - 1));
    constexpr F limit = static_cast<F>(smallest);                                          // a power of two: exact
    return v >= -limit && v < limit ? U(static_cast<std::make_signed_t<U>>(v)) : smallest;
}
#if defined(X64_SCALAR_X86)
template <class U> X64_INLINE U x64_cvttss2si(const V256& s) {
    if constexpr (sizeof(U) == 8) return U(_mm_cvttss_si64(x64_ps(s)));
    else return U(_mm_cvttss_si32(x64_ps(s)));
}
template <class U> X64_INLINE U x64_cvttsd2si(const V256& s) {
    if constexpr (sizeof(U) == 8) return U(_mm_cvttsd_si64(x64_pd(s)));
    else return U(_mm_cvttsd_si32(x64_pd(s)));
}
template <class U> X64_INLINE U x64_cvtss2si(const V256& s) {
    if constexpr (sizeof(U) == 8) return U(_mm_cvtss_si64(x64_ps(s)));
    else return U(_mm_cvtss_si32(x64_ps(s)));
}
template <class U> X64_INLINE U x64_cvtsd2si(const V256& s) {
    if constexpr (sizeof(U) == 8) return U(_mm_cvtsd_si64(x64_pd(s)));
    else return U(_mm_cvtsd_si32(x64_pd(s)));
}
#else
template <class U> X64_INLINE U x64_cvttss2si(const V256& s) { return x64_to_integer<U>(x64_low_float(s)); }
template <class U> X64_INLINE U x64_cvttsd2si(const V256& s) { return x64_to_integer<U>(x64_low_double(s)); }
// Rounded as MXCSR says first, and then looked at: 2147483647.5 does not fit.
template <class U> X64_INLINE U x64_cvtss2si(const V256& s) { return x64_to_integer<U>(std::nearbyint(x64_low_float(s))); }
template <class U> X64_INLINE U x64_cvtsd2si(const V256& s) { return x64_to_integer<U>(std::nearbyint(x64_low_double(s))); }
#endif

// ---------------------------------------------------------------------------------------------------- moves
// Only bits move: no instruction here changes a NaN. A load of less than 16 bytes clears the rest: the emitter loads into a zeroed temporary and copies it all.
X64_INLINE void x64_movaps(V256& d, const V256& s) { x64_set_i(d, x64_i(s)); }
X64_INLINE void x64_movss(V256& d, const V256& s) { x64_set_ps(d, simde_mm_move_ss(x64_ps(d), x64_ps(s))); }                // between registers: the rest stays
X64_INLINE void x64_movsd(V256& d, const V256& s) { x64_set_pd(d, simde_mm_move_sd(x64_pd(d), x64_pd(s))); }                // also what movlps loads
X64_INLINE void x64_movq(V256& d, const V256& s) { x64_set_i(d, simde_mm_move_epi64(x64_i(s))); }                           // the upper 8 bytes become 0
X64_INLINE void x64_movlhps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_movelh_ps(x64_ps(d), x64_ps(s))); }            // low to high; what movhps loads
X64_INLINE void x64_movhlps(V256& d, const V256& s) { x64_set_ps(d, simde_mm_movehl_ps(x64_ps(d), x64_ps(s))); }            // high to low
X64_INLINE void x64_store_high(uint64_t address, const V256& s) { V256 high{}; high.q[0] = s.q[1]; x64_vstore(address, high, 8); }

// movd and movq from and to a general register.
X64_INLINE void x64_set_dword(V256& d, uint32_t v) { x64_set_i(d, simde_mm_cvtsi32_si128(static_cast<int32_t>(v))); }
X64_INLINE void x64_set_qword(V256& d, uint64_t v) { x64_set_i(d, simde_mm_cvtsi64_si128(static_cast<int64_t>(v))); }
X64_INLINE uint32_t x64_low_dword(const V256& s) { return static_cast<uint32_t>(simde_mm_cvtsi128_si32(x64_i(s))); }
X64_INLINE uint64_t x64_low_qword(const V256& s) { return static_cast<uint64_t>(simde_mm_cvtsi128_si64(x64_i(s))); }

// The signs, bit 0 being that of the first element.
X64_INLINE uint32_t x64_movmskps(const V256& s) { return static_cast<uint32_t>(simde_mm_movemask_ps(x64_ps(s))); }
X64_INLINE uint32_t x64_movmskpd(const V256& s) { return static_cast<uint32_t>(simde_mm_movemask_pd(x64_pd(s))); }

#endif  // NUE_LEGACY_X64_SSE_SCALAR_H
