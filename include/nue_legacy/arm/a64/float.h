// Scalar floating point for recompiled 64-bit code: thin names over the header set in src/legacy/arm/third_party/totk-pc-recomp, one for each instruction. How they come by
// the results of the processor, and which modes of FPCR are exact, is in src/legacy/arm/a64/emit/FLOAT.md.
//
// The host computes, rounding to nearest and flushing small numbers when the guest does (a64_set_fpcr sees to both), and one comparison of the result decides whether the
// console could say something else: a NaN, the smallest normal number, or any result at all while the guest rounds in another direction. Only those go to a function
// outside the usual path. So FPCR may change at any time, no option is needed for that, and the usual path does not look at it.
//
// The cumulative flags of FPSR are not kept on that path. With A64_FLOAT_STATUS defined as 1, for all recompiled code of a program, every function here calculates in whole
// numbers instead (float_exact.h) and keeps them: many times slower.
#pragma once
#include "nue_legacy/arm/a64/memory.h"

#include <cstring>
#include "totk-pc-recomp/cpu.h"
#if defined(__x86_64__)
#define RT_FPFORM 1                                                          // shorter tests of a result and cvttss2si: the same results (simd_fp.h)
#endif
namespace nue::legacy::arm::a64_set {
#include "totk-pc-recomp/simd.h"
}

#ifndef A64_FLOAT_STATUS
#define A64_FLOAT_STATUS 0
#endif
#if A64_FLOAT_STATUS
#include "nue_legacy/arm/a64/float_exact.h"
#endif
#define A64_FP [[gnu::always_inline]] inline

namespace nue::legacy::arm {

// How a number becomes a whole one. The first five are those of the header set. By mode: as FPCR says; frintx is that too, and raises a flag when it changed the number.
enum A64Rounding { kA64ToNearest, kA64Up, kA64Down, kA64TowardsZero, kA64Away, kA64ByModeExact, kA64ByMode };

// ---- the lowest lane of a vector register, and a register with one number in it and nothing else
typedef float A64Lanes32 __attribute__((vector_size(16)));
typedef double A64Lanes64 __attribute__((vector_size(16)));
A64_FP float a64_s(const unsigned __int128& v) { float r; std::memcpy(&r, &v, 4); return r; }
A64_FP double a64_d(const unsigned __int128& v) { double r; std::memcpy(&r, &v, 8); return r; }
A64_FP unsigned __int128 a64_v(float r) { return (unsigned __int128)(A64Lanes32{r, 0, 0, 0}); }
A64_FP unsigned __int128 a64_v(double r) { return (unsigned __int128)(A64Lanes64{r, 0}); }

// ---- what the compiler must not know. It works with constants by itself, takes x * 1 for x, and an operation for the same as an equal one before it, all as if small
// numbers were never flushed and nobody changed the mode. No instruction comes of these two; as they read FPCR, a change of that lies between two of them.
#if defined(__x86_64__)
#define A64_HIDE(v) __asm__("" : "+x"(v) : "m"(c.fpcr))
#else
#define A64_HIDE(v) __asm__("" : "+w"(v) : "m"(c.fpcr))
#endif
template <class F> A64_FP F a64_hidden(const A64Context& c, F v) { A64_HIDE(v); return v; }
template <class F> A64_FP F a64_unknown(const A64Context& c, F v) { if (__builtin_constant_p(v)) A64_HIDE(v); return v; }

// ---- bits, and no arithmetic: a NaN stays what it is, and nothing is flushed
A64_FP float a64_fabs_s(float n) { return __builtin_fabsf(n); }
A64_FP double a64_fabs_d(double n) { return __builtin_fabs(n); }
A64_FP float a64_fneg_s(float n) { return -n; }
A64_FP double a64_fneg_d(double n) { return -n; }

// ---- arithmetic. a64_fadd_s(c, n, m); a64_fsqrt_s(c, n); a64_fmadd_s(c, n, m, a), in the order of the instruction, rounded once
#if A64_FLOAT_STATUS
A64_FP uint32_t a64_bits(float v) { return __builtin_bit_cast(uint32_t, v); }
A64_FP uint64_t a64_bits(double v) { return __builtin_bit_cast(uint64_t, v); }
// `operation` is a function of float_exact.h with its operands, and FPCR and the flags behind them.
#define A64_KEEP(operation, ...) uint32_t status = 0; const auto r = a64_exact::operation(__VA_ARGS__, c.fpcr, status); c.fpsr |= status
#define A64_FP_ONE(name, op, exact)                                                                                                                \
    A64_FP float a64_##name##_s(A64Context& c, float n) { A64_KEEP(exact, a64_bits(n)); return __builtin_bit_cast(float, r); }                      \
    A64_FP double a64_##name##_d(A64Context& c, double n) { A64_KEEP(exact, a64_bits(n)); return __builtin_bit_cast(double, r); }
#define A64_FP_TWO(name, op, exact)                                                                                                                \
    A64_FP float a64_##name##_s(A64Context& c, float n, float m) { A64_KEEP(exact, a64_bits(n), a64_bits(m)); return __builtin_bit_cast(float, r); } \
    A64_FP double a64_##name##_d(A64Context& c, double n, double m) { A64_KEEP(exact, a64_bits(n), a64_bits(m)); return __builtin_bit_cast(double, r); }
#define A64_FP_THREE(name, exact, n_sign, a_sign)                                                                                                  \
    A64_FP float a64_##name##_s(A64Context& c, float n, float m, float a) { A64_KEEP(exact, a64_bits(n), a64_bits(m), a64_bits(a)); return __builtin_bit_cast(float, r); } \
    A64_FP double a64_##name##_d(A64Context& c, double n, double m, double a) { A64_KEEP(exact, a64_bits(n), a64_bits(m), a64_bits(a)); return __builtin_bit_cast(double, r); }
#else
#define A64_FP_ONE(name, op, exact)                                                                                                                \
    A64_FP float a64_##name##_s(A64Context& c, float n) { return a64_set::op_s(&c, a64_set::op, a64_unknown(c, n), 0.0f, 0.0f); }                    \
    A64_FP double a64_##name##_d(A64Context& c, double n) { return a64_set::op_d(&c, a64_set::op, a64_unknown(c, n), 0.0, 0.0); }
#define A64_FP_TWO(name, op, exact)                                                                                                                \
    A64_FP float a64_##name##_s(A64Context& c, float n, float m) { return a64_set::op_s(&c, a64_set::op, a64_unknown(c, n), a64_unknown(c, m), 0.0f); } \
    A64_FP double a64_##name##_d(A64Context& c, double n, double m) { return a64_set::op_d(&c, a64_set::op, a64_unknown(c, n), a64_unknown(c, m), 0.0); }
// The signs are turned before anything else happens, those of NaN as well.
#define A64_FP_THREE(name, exact, n_sign, a_sign)                                                                                                  \
    A64_FP float a64_##name##_s(A64Context& c, float n, float m, float a) {                                                                        \
        return a64_set::op_s(&c, a64_set::FOP_MADD, a_sign a64_unknown(c, a), n_sign a64_unknown(c, n), a64_unknown(c, m)); }                       \
    A64_FP double a64_##name##_d(A64Context& c, double n, double m, double a) {                                                                    \
        return a64_set::op_d(&c, a64_set::FOP_MADD, a_sign a64_unknown(c, a), n_sign a64_unknown(c, n), a64_unknown(c, m)); }
#endif
A64_FP_TWO(fadd, FOP_ADD, add)
A64_FP_TWO(fsub, FOP_SUB, sub)
A64_FP_TWO(fmul, FOP_MUL, mul)
A64_FP_TWO(fnmul, FOP_NMUL, nmul)
A64_FP_TWO(fdiv, FOP_DIV, div)
A64_FP_TWO(fmax, FOP_MAX, max)
A64_FP_TWO(fmin, FOP_MIN, min)
A64_FP_TWO(fmaxnm, FOP_MAXNM, maxnm)
A64_FP_TWO(fminnm, FOP_MINNM, minnm)
A64_FP_ONE(fsqrt, FOP_SQRT, sqrt)
A64_FP_THREE(fmadd, madd, , )                                                // a + n * m
A64_FP_THREE(fmsub, msub, -, )                                               // a - n * m
A64_FP_THREE(fnmadd, nmadd, -, -)                                            // -a - n * m
A64_FP_THREE(fnmsub, nmsub, , -)                                             // n * m - a
#undef A64_FP_ONE
#undef A64_FP_TWO
#undef A64_FP_THREE

// ---- comparison: the four flags. Less 1000, equal 0110, greater 0010, unordered 0011. The operands are hidden, or the compiler would join the comparison with a choice
// between the same two numbers to a minimum, which flushes what it chooses, and would compare a number that came as an integer with 0 by its bits.
#if A64_FLOAT_STATUS
template <class F> A64_FP void a64_compare(A64Context& c, F n, F m, bool any_nan) {
    A64_KEEP(compare, a64_bits(n), a64_bits(m), any_nan);
    c.n = r >> 3 & 1, c.z = r >> 2 & 1, c.c = r >> 1 & 1, c.o = r & 1;
}
#else
template <class F> A64_FP void a64_compare(A64Context& c, F n, F m, bool) {
    A64_HIDE(n);
    A64_HIDE(m);
    c.n = n < m;
    c.z = n == m;
    c.c = !(n < m);
    c.o = __builtin_isunordered(n, m);
}
#endif
A64_FP void a64_fcmp_s(A64Context& c, float n, float m) { a64_compare(c, n, m, false); }
A64_FP void a64_fcmp_d(A64Context& c, double n, double m) { a64_compare(c, n, m, false); }
A64_FP void a64_fcmpe_s(A64Context& c, float n, float m) { a64_compare(c, n, m, true); }       // every NaN is an invalid operation: another flag of FPSR, and nothing else
A64_FP void a64_fcmpe_d(A64Context& c, double n, double m) { a64_compare(c, n, m, true); }

// ---- to a whole number: a64_frint_s(c, n, kA64Up); a64_fcvts_s<32>(c, n, kA64TowardsZero, 16) to an integer with a sign of 32 bits, 16 of them behind the point; fcvtu without a sign.
// What does not fit becomes the nearest one that does, NaN becomes 0. A result of 32 bits has zeros above.
#if A64_FLOAT_STATUS
A64_FP a64_exact::Rounding a64_rounding(const A64Context& c, A64Rounding how) { return how >= kA64ByModeExact ? a64_exact::rounding_of(c.fpcr) : a64_exact::Rounding(how); }
A64_FP float a64_frint_s(A64Context& c, float n, A64Rounding how) { A64_KEEP(round_integral, a64_bits(n), a64_rounding(c, how), how == kA64ByModeExact); return __builtin_bit_cast(float, r); }
A64_FP double a64_frint_d(A64Context& c, double n, A64Rounding how) { A64_KEEP(round_integral, a64_bits(n), a64_rounding(c, how), how == kA64ByModeExact); return __builtin_bit_cast(double, r); }
#define A64_FP_TO(name, F, end, is_unsigned, sign)                                                                                                       \
    template <uint32_t kBits> A64_FP uint64_t name(A64Context& c, F n, A64Rounding how, uint32_t behind = 0) {                                      \
        A64_KEEP(to_integer, a64_bits(n), behind, kBits, is_unsigned, a64_exact::Rounding(how)); return r; }
#define A64_FP_FROM(name, F, end, is_unsigned)                                                                                                     \
    template <uint32_t kBits> A64_FP F name(A64Context& c, uint64_t n, uint32_t behind = 0) {                                                       \
        A64_KEEP(from_integer<decltype(a64_bits(F()))>, n, behind, kBits, is_unsigned); return __builtin_bit_cast(F, r); }
#else
A64_FP float a64_frint_s(A64Context& c, float n, A64Rounding how) { return a64_set::frint_s(&c, n, how); }
A64_FP double a64_frint_d(A64Context& c, double n, A64Rounding how) { return a64_set::frint_d(&c, n, how); }
#if defined(__aarch64__)
// The host has the instruction itself, with the same limits, and flushes when the guest does.
#define A64_FP_SAME(letter, sign, width, lane) { uint64_t r; __asm__("fcvt" letter sign " %" width "0, %" lane "1" : "=r"(r) : "w"(n), "m"(c.fpcr)); return r; }
#define A64_FP_SAME_EACH(sign, width, lane)                                                                                                        \
    switch (how) {                                                                                                                                 \
        case kA64ToNearest: A64_FP_SAME("n", sign, width, lane)                                                                                    \
        case kA64Up: A64_FP_SAME("p", sign, width, lane)                                                                                           \
        case kA64Down: A64_FP_SAME("m", sign, width, lane)                                                                                         \
        case kA64TowardsZero: A64_FP_SAME("z", sign, width, lane)                                                                                  \
        default: A64_FP_SAME("a", sign, width, lane)                                                                                               \
    }
#define A64_FP_HOST(sign, lane) if (!behind) { if constexpr (kBits == 64) A64_FP_SAME_EACH(sign, "x", lane) else A64_FP_SAME_EACH(sign, "w", lane) }
#else
#define A64_FP_HOST(sign, lane)
#endif
#define A64_FP_TO(name, F, end, is_unsigned, sign)                                                                                                 \
    template <uint32_t kBits> A64_FP uint64_t name(A64Context& c, F n, A64Rounding how, uint32_t behind = 0) {                                      \
        A64_FP_HOST(sign, #end)                                                                                                                     \
        return a64_set::toint_##end(&c, n, how, int(behind), int(kBits), is_unsigned); }
#define A64_FP_FROM(name, F, end, is_unsigned)                                                                                                     \
    template <uint32_t kBits> A64_FP F name(A64Context& c, uint64_t n, uint32_t behind = 0) {                                                       \
        return a64_set::fromint_##end(&c, n, int(kBits), is_unsigned, int(behind)); }
#endif
A64_FP_TO(a64_fcvts_s, float, s, 0, "s")
A64_FP_TO(a64_fcvts_d, double, d, 0, "s")
A64_FP_TO(a64_fcvtu_s, float, s, 1, "u")
A64_FP_TO(a64_fcvtu_d, double, d, 1, "u")
// ---- and from one: a64_scvtf_s<64>(c, c.x[1], 16)
A64_FP_FROM(a64_scvtf_s, float, s, 0)
A64_FP_FROM(a64_scvtf_d, double, d, 0)
A64_FP_FROM(a64_ucvtf_s, float, s, 1)
A64_FP_FROM(a64_ucvtf_d, double, d, 1)
#undef A64_FP_TO
#undef A64_FP_HOST
#undef A64_FP_FROM

// ---- between half, single and double: a64_fcvt_d_s gives a double for a single. A half is its bits
#if A64_FLOAT_STATUS
A64_FP double a64_fcvt_d_s(A64Context& c, float n) { A64_KEEP(convert<uint64_t>, a64_bits(n)); return __builtin_bit_cast(double, r); }
A64_FP float a64_fcvt_s_d(A64Context& c, double n) { A64_KEEP(convert<uint32_t>, a64_bits(n)); return __builtin_bit_cast(float, r); }
A64_FP uint16_t a64_fcvt_h_s(A64Context& c, float n) { A64_KEEP(convert<uint16_t>, a64_bits(n)); return r; }
A64_FP uint16_t a64_fcvt_h_d(A64Context& c, double n) { A64_KEEP(convert<uint16_t>, a64_bits(n)); return r; }
A64_FP float a64_fcvt_s_h(A64Context& c, uint16_t n) { A64_KEEP(convert<uint32_t>, n); return __builtin_bit_cast(float, r); }
A64_FP double a64_fcvt_d_h(A64Context& c, uint16_t n) { A64_KEEP(convert<uint64_t>, n); return __builtin_bit_cast(double, r); }
#undef A64_KEEP
#else
A64_FP double a64_fcvt_d_s(A64Context& c, float n) { return a64_set::simd_s2d(&c, a64_unknown(c, n)); }
A64_FP float a64_fcvt_s_d(A64Context& c, double n) { return a64_set::simd_d2s(&c, a64_unknown(c, n)); }
A64_FP uint16_t a64_fcvt_h_s(A64Context& c, float n) { return a64_set::simd_s2h(&c, n); }
A64_FP uint16_t a64_fcvt_h_d(A64Context& c, double n) { return a64_set::simd_dd2h(&c, n); }
A64_FP float a64_fcvt_s_h(A64Context& c, uint16_t n) { return a64_set::simd_h2s(&c, n); }
A64_FP double a64_fcvt_d_h(A64Context& c, uint16_t n) { return a64_set::simd_h2d(&c, n); }
#endif

}  // namespace nue::legacy::arm
