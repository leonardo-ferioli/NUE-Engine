// Floating point of the SH-4: what an instruction does under each setting of FPSCR.PR and SZ. Generated code and the interpreter use the same functions. Registers are bit patterns (context.hpp); to_float and to_bits
// are the way to a number and back.
//
//   fadd(ctx, n, m)          fadd FRm,FRn: asks FPSCR.PR when it runs. n and m are the fields of the instruction as numbers of registers
//   fadd_s, fadd_d           the single and the double form alone, for code whose mode is known (src/legacy/sh/analyse/modes.hpp). A double uses the register pair n & 14
//
// The arithmetic is the host's, in the mode that rounding.hpp has set: towards zero or to the nearest, small numbers as zero or not. So this must be called between enter_guest and leave_guest, and the code that uses it
// is compiled with -frounding-math -ffp-contract=off (nue_sh_generated_options). A result that is no number is the one NaN that the chip makes, whatever the host's is; a program that never looks at the bits of one can
// be compiled with SH_HOST_NAN, everywhere the same, and saves a comparison for each operation.
//
// Not here: the cause and flag fields of FPSCR keep what the program wrote, and the enable fields cause no exception.
#pragma once

#include "nue_legacy/sh/memory.hpp"
#include "nue_legacy/sh/rounding.hpp"

#include <cstring>

#if defined(NUE_MACHINE_MXCSR)
#include <emmintrin.h>
#if defined(__FMA__)
#include <immintrin.h>
#endif
#endif

namespace nue::legacy::sh::ops::fpu {

inline float to_float(uint32_t bits) { float v; std::memcpy(&v, &bits, 4); return v; }
inline uint32_t to_bits(float v) { uint32_t bits; std::memcpy(&bits, &v, 4); return bits; }
inline double to_double(uint32_t high, uint32_t low) { const uint64_t bits = uint64_t(high) << 32 | low; double v; std::memcpy(&v, &bits, 8); return v; }
inline double pair(const uint32_t* first) { return to_double(first[0], first[1]); }                         // DRn: pair(&ctx.fr[n])
inline void set_pair(uint32_t* first, double v) { uint64_t bits; std::memcpy(&bits, &v, 8); first[0] = uint32_t(bits >> 32); first[1] = uint32_t(bits); }

// The chip's NaN. Its quiet ones have the top bit of the fraction clear, the other way round than x64 and ARM64 hosts have it.
inline constexpr uint32_t kNan = 0x7FBFFFFFu, kNanHigh = 0x7FF7FFFFu, kNanLow = 0xFFFFFFFFu;

// Results of arithmetic.
inline uint32_t single(float v) {
#if defined(SH_HOST_NAN)
    return to_bits(v);
#else
    return v == v ? to_bits(v) : kNan;
#endif
}
inline void set_result(uint32_t* first, double v) {
#if !defined(SH_HOST_NAN)
    if (!(v == v)) { first[0] = kNanHigh; first[1] = kNanLow; return; }
#endif
    set_pair(first, v);
}

// ---- values
// The host's instruction and not the C library's function, which is a call and sets errno.
inline float square_root(float v) {
#if defined(NUE_MACHINE_MXCSR)
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v)));
#elif defined(__aarch64__)
    float r;
    __asm__("fsqrt %s0, %s1" : "=w"(r) : "w"(v));
    return r;
#else
    return __builtin_sqrtf(v);
#endif
}
inline double square_root(double v) {
#if defined(NUE_MACHINE_MXCSR)
    return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(), _mm_set_sd(v)));
#elif defined(__aarch64__)
    double r;
    __asm__("fsqrt %d0, %d1" : "=w"(r) : "w"(v));
    return r;
#else
    return __builtin_sqrt(v);
#endif
}

// a * b + c with one rounding, on a host that has no instruction for it. The product of two singles is exact in a double. The sum is not always, and rounding it to 53 bits and then to 24 is not the same as rounding once:
//   towards zero it is: what is cut off twice is cut off;
//   to the nearest, the first rounding can end in the middle between two singles and lose on which side the sum was. So the double is made odd when it is not exact (Boldo and Melquiond: the last bit says that something
//   was lost), which keeps it off every such middle. What was lost is the error of a sum, which doubles can hold (Knuth's two-sum).
inline float multiply_add_in_double(float a, float b, float c, bool nearest) {
    const double product = double(a) * double(b), addend = double(c);
    double sum = product + addend;
    if (nearest) {
        const double part = sum - product;
        const double rest = sum - part;
        const double lost_product = product - rest, lost_addend = addend - part;
        const double lost = lost_product + lost_addend;
        uint64_t bits;
        std::memcpy(&bits, &sum, 8);
        if ((lost > 0 || lost < 0) && !(bits & 1)) {                          // neither when the sum is infinite or no number
            bits = (lost > 0) == (sum > 0) ? bits + 1 : bits - 1;
            std::memcpy(&sum, &bits, 8);
        }
    }
    return float(sum);
}
inline float multiply_add(float a, float b, float c, bool nearest) {
#if defined(__aarch64__)
    (void)nearest;
    float r;
    __asm__("fmadd %s0, %s1, %s2, %s3" : "=w"(r) : "w"(a), "w"(b), "w"(c));
    return r;
#elif defined(NUE_MACHINE_MXCSR) && defined(__FMA__)
    (void)nearest;
    return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c)));
#else
    return multiply_add_in_double(a, b, c, nearest);
#endif
}

// `ftrc`: cuts off whatever RM says, and what does not fit in 32 bits becomes the largest or the smallest number that does; a NaN the smallest.
inline uint32_t truncated(double v) {
    if (!(v > -2147483649.0)) return 0x80000000u;
    if (v >= 2147483648.0) return 0x7FFFFFFFu;
    return uint32_t(int32_t(v));
}

// ---- arithmetic, comparisons, conversions
inline void fadd_s(Context& ctx, unsigned n, unsigned m) { ctx.fr[n] = single(to_float(ctx.fr[n]) + to_float(ctx.fr[m])); }
inline void fsub_s(Context& ctx, unsigned n, unsigned m) { ctx.fr[n] = single(to_float(ctx.fr[n]) - to_float(ctx.fr[m])); }
inline void fmul_s(Context& ctx, unsigned n, unsigned m) { ctx.fr[n] = single(to_float(ctx.fr[n]) * to_float(ctx.fr[m])); }
inline void fdiv_s(Context& ctx, unsigned n, unsigned m) { ctx.fr[n] = single(to_float(ctx.fr[n]) / to_float(ctx.fr[m])); }
inline void fcmp_eq_s(Context& ctx, unsigned n, unsigned m) { ctx.t = to_float(ctx.fr[n]) == to_float(ctx.fr[m]); }          // a NaN is equal to nothing, and not greater either
inline void fcmp_gt_s(Context& ctx, unsigned n, unsigned m) { ctx.t = to_float(ctx.fr[n]) > to_float(ctx.fr[m]); }
inline void fsqrt_s(Context& ctx, unsigned n) { ctx.fr[n] = single(square_root(to_float(ctx.fr[n]))); }
inline void float_fpul_s(Context& ctx, unsigned n) { ctx.fr[n] = to_bits(float(int32_t(ctx.fpul))); }
inline void ftrc_s(Context& ctx, unsigned m) { ctx.fpul = truncated(double(to_float(ctx.fr[m]))); }

inline void fadd_d(Context& ctx, unsigned n, unsigned m) { uint32_t* to = &ctx.fr[n & 14]; set_result(to, pair(to) + pair(&ctx.fr[m & 14])); }
inline void fsub_d(Context& ctx, unsigned n, unsigned m) { uint32_t* to = &ctx.fr[n & 14]; set_result(to, pair(to) - pair(&ctx.fr[m & 14])); }
inline void fmul_d(Context& ctx, unsigned n, unsigned m) { uint32_t* to = &ctx.fr[n & 14]; set_result(to, pair(to) * pair(&ctx.fr[m & 14])); }
inline void fdiv_d(Context& ctx, unsigned n, unsigned m) { uint32_t* to = &ctx.fr[n & 14]; set_result(to, pair(to) / pair(&ctx.fr[m & 14])); }
inline void fcmp_eq_d(Context& ctx, unsigned n, unsigned m) { ctx.t = pair(&ctx.fr[n & 14]) == pair(&ctx.fr[m & 14]); }
inline void fcmp_gt_d(Context& ctx, unsigned n, unsigned m) { ctx.t = pair(&ctx.fr[n & 14]) > pair(&ctx.fr[m & 14]); }
inline void fsqrt_d(Context& ctx, unsigned n) { uint32_t* to = &ctx.fr[n & 14]; set_result(to, square_root(pair(to))); }
inline void float_fpul_d(Context& ctx, unsigned n) { set_pair(&ctx.fr[n & 14], double(int32_t(ctx.fpul))); }
inline void ftrc_d(Context& ctx, unsigned m) { ctx.fpul = truncated(pair(&ctx.fr[m & 14])); }

inline bool doubles(const Context& ctx) { return (ctx.fpscr & kFpscrPr) != 0; }
inline void fadd(Context& ctx, unsigned n, unsigned m) { if (doubles(ctx)) fadd_d(ctx, n, m); else fadd_s(ctx, n, m); }
inline void fsub(Context& ctx, unsigned n, unsigned m) { if (doubles(ctx)) fsub_d(ctx, n, m); else fsub_s(ctx, n, m); }
inline void fmul(Context& ctx, unsigned n, unsigned m) { if (doubles(ctx)) fmul_d(ctx, n, m); else fmul_s(ctx, n, m); }
inline void fdiv(Context& ctx, unsigned n, unsigned m) { if (doubles(ctx)) fdiv_d(ctx, n, m); else fdiv_s(ctx, n, m); }
inline void fcmp_eq(Context& ctx, unsigned n, unsigned m) { if (doubles(ctx)) fcmp_eq_d(ctx, n, m); else fcmp_eq_s(ctx, n, m); }
inline void fcmp_gt(Context& ctx, unsigned n, unsigned m) { if (doubles(ctx)) fcmp_gt_d(ctx, n, m); else fcmp_gt_s(ctx, n, m); }
inline void fsqrt(Context& ctx, unsigned n) { if (doubles(ctx)) fsqrt_d(ctx, n); else fsqrt_s(ctx, n); }
inline void float_fpul(Context& ctx, unsigned n) { if (doubles(ctx)) float_fpul_d(ctx, n); else float_fpul_s(ctx, n); }
inline void ftrc(Context& ctx, unsigned m) { if (doubles(ctx)) ftrc_d(ctx, m); else ftrc_s(ctx, m); }

// `fmac FR0,FRm,FRn` has only a single form, `fcnvds DRm,FPUL` and `fcnvsd FPUL,DRn` one for doubles; the manual leaves open what they do in the other mode, and here it makes no difference.
inline void fmac(Context& ctx, unsigned n, unsigned m) {
    ctx.fr[n] = single(multiply_add(to_float(ctx.fr[0]), to_float(ctx.fr[m]), to_float(ctx.fr[n]), (ctx.fpscr & kFpscrRound) != 1));
}
inline void fcnvds(Context& ctx, unsigned m) { ctx.fpul = single(float(pair(&ctx.fr[m & 14]))); }
inline void fcnvsd(Context& ctx, unsigned n) { set_result(&ctx.fr[n & 14], double(to_float(ctx.fpul))); }

// `fabs` and `fneg` change bit 31 of FRn and nothing else. In a pair FRn is the high word, so it is the sign in both modes.
inline void fabs(Context& ctx, unsigned n) { ctx.fr[n] &= 0x7FFFFFFFu; }
inline void fneg(Context& ctx, unsigned n) { ctx.fr[n] ^= 0x80000000u; }

// ---- `fmov` of a pair (SZ = 1). Bit 0 of the field chooses the bank: DRn when it is clear, XD(n - 1) when it is set.
inline uint32_t* pair_at(Context& ctx, unsigned field) { return (field & 1 ? ctx.xf : ctx.fr) + (field & 14); }
inline void move_pair(Context& ctx, unsigned n, unsigned m) {
    const uint32_t* from = pair_at(ctx, m);
    uint32_t* to = pair_at(ctx, n);
    const uint32_t first = from[0], second = from[1];
    to[0] = first;
    to[1] = second;
}
// In memory the first register is at the lower address, whatever the byte order: that is not how a double lies in the memory of a little-endian SH-4, and compilers know it. What is not plain memory gets all eight bytes
// at once (Host::read: the first register in the high half).
template <class M> inline void load_pair(Context& ctx, const uint8_t* base, uint32_t address, unsigned field) {
    uint32_t* to = pair_at(ctx, field);
    if (M::direct(address)) [[likely]] {
        const uint32_t first = load_memory<M, uint32_t>(base, address), second = load_memory<M, uint32_t>(base, address + 4);
        to[0] = first;
        to[1] = second;
        return;
    }
    const uint64_t both = ctx.host->read(ctx, address, 8);
    to[0] = uint32_t(both >> 32);
    to[1] = uint32_t(both);
}
template <class M> inline void store_pair(Context& ctx, uint8_t* base, uint32_t address, unsigned field) {
    const uint32_t* from = pair_at(ctx, field);
    if (M::direct(address)) [[likely]] {
        store_memory<M, uint32_t>(base, address, from[0]);
        store_memory<M, uint32_t>(base, address + 4, from[1]);
        return;
    }
    ctx.host->write(ctx, address, uint64_t(from[0]) << 32 | from[1], 8);
}
// In functions that use a store queue or the cache as memory (memory.hpp).
template <class M> inline void load_pair_inner(Context& ctx, const uint8_t* base, uint32_t address, unsigned field) {
    const uint8_t* p = M::inner(ctx, address);
    if (!p) return load_pair<M>(ctx, base, address, field);
    uint32_t* to = pair_at(ctx, field);
    to[0] = sh::detail::load_at<M, uint32_t>(p);
    to[1] = sh::detail::load_at<M, uint32_t>(p + 4);
}
template <class M> inline void store_pair_inner(Context& ctx, uint8_t* base, uint32_t address, unsigned field) {
    uint8_t* p = M::inner(ctx, address);
    if (!p) return store_pair<M>(ctx, base, address, field);
    const uint32_t* from = pair_at(ctx, field);
    sh::detail::store_at<M, uint32_t>(p, from[0]);
    sh::detail::store_at<M, uint32_t>(p + 4, from[1]);
}

// What SH_CHECK_MODES calls: the code at `at` was written for one setting of a bit of FPSCR.
inline void check_mode(const Context& ctx, uint32_t at, uint32_t bit, bool set) {
    if (((ctx.fpscr & bit) != 0) != set) [[unlikely]]
        fatal("sh: the code at %08X was translated for FPSCR.%s = %d, and runs with FPSCR %08X", unsigned(at), bit == kFpscrPr ? "PR" : "SZ", set ? 1 : 0, unsigned(ctx.fpscr));
}

}  // namespace nue::legacy::sh::ops::fpu

// ---- the words of generated code that belong to this group (recomp.h has the others). Like those, a port can replace them from its runtime header.
#ifndef SH_LOAD_PAIR
#define SH_LOAD_PAIR(address, field) (::nue::legacy::sh::ops::fpu::load_pair<SH_MEMORY>(ctx, base, (address), (field)))
#define SH_STORE_PAIR(address, field) (::nue::legacy::sh::ops::fpu::store_pair<SH_MEMORY>(ctx, base, (address), (field)))
#define SH_INNER_LOAD_PAIR(address, field) (::nue::legacy::sh::ops::fpu::load_pair_inner<SH_MEMORY>(ctx, base, (address), (field)))
#define SH_INNER_STORE_PAIR(address, field) (::nue::legacy::sh::ops::fpu::store_pair_inner<SH_MEMORY>(ctx, base, (address), (field)))
#endif

// In front of an instruction that is written in one form only, because the recompiler knows what PR (SH_SINGLE, SH_DOUBLE) or SZ (SH_ONE, SH_PAIR) is there. They are nothing, until the generated code is compiled with
// SH_CHECK_MODES: then each of them looks, and a program that comes there in another mode stops with the address. What the recompiler takes for granted is in src/legacy/sh/analyse/modes.md.
#ifdef SH_CHECK_MODES
#define SH_KNOWN_MODE(at, bit, set) ::nue::legacy::sh::ops::fpu::check_mode(ctx, uint32_t(at), ::nue::legacy::sh::bit, (set));
#else
#define SH_KNOWN_MODE(at, bit, set)
#endif
#define SH_SINGLE(at) SH_KNOWN_MODE(at, kFpscrPr, false)
#define SH_DOUBLE(at) SH_KNOWN_MODE(at, kFpscrPr, true)
#define SH_ONE(at) SH_KNOWN_MODE(at, kFpscrSz, false)
#define SH_PAIR(at) SH_KNOWN_MODE(at, kFpscrSz, true)
