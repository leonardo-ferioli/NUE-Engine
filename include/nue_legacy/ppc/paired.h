// Paired singles and quantised loads and stores of the 750 family, for the generated code (code.h includes it). Owner: package ppc-paired.
//
//   PPCPair                     a register as one vector, made from ctx.f3 and given back to it: ctx.f3 = ppc_ps_add(ctx.f4, ctx.f5);
//   ppc_ps_*                    the arithmetic. Each half is rounded to single; a * c + b is rounded once. Right to the bit while the operands are singles
//   ppc_exact_ps_*              the same to the last bit whatever the halves hold, by float.h's functions (option exact_single)
//   ppc_psq_load, _store        through a GQR that is read at run time. ppc_psq_load_as, _store_as: the format is known. The macros at the end are what the code writes
//
// GQR: bits 0-2 store type, 8-13 store scale, 16-18 load type, 24-29 load scale. Types 0 float, 4 u8, 5 u16, 6 s8, 7 s16. The scale is a 6-bit signed exponent:
// a load divides by 2^scale, a store multiplies by it, clamps to the type and cuts the fraction off.
//
// The vectors are clang's own and not simde's (which they turn into without a cast): the compiler then sees that a pair which was just rounded need not be rounded
// again to be stored. tests/legacy/ppc/paired/README.md says where results differ from the consoles.
#pragma once
#include "nue_legacy/ppc/float.h"
#include "nue_legacy/ppc/memory.h"

#include <atomic>
#include <limits>

#include <x86/fma.h>

namespace nue::legacy::ppc {

typedef double PPCHalves __attribute__((vector_size(16)));              // the first half in lane 0
typedef uint64_t PPCHalfBits __attribute__((vector_size(16)));
typedef uint32_t PPCHalfWords __attribute__((vector_size(16)));         // the low word of a half comes first
typedef int32_t PPCHalfInts __attribute__((vector_size(16)));
typedef float PPCSingles __attribute__((vector_size(8)));

// The register is read and written in one piece: a vector that is read right after its two halves were written one by one waits for both.
struct PPCPair {
    PPCHalves v;
    PPCPair(PPCHalves halves) : v(halves) {}
    PPCPair(double first, double second) : v{first, second} {}
    PPCPair(const PPCFRegister& r) : v(*reinterpret_cast<const PPCHalves*>(&r)) {}
    operator PPCFRegister() const { PPCFRegister r; *reinterpret_cast<PPCHalves*>(&r) = v; return r; }
};
static_assert(sizeof(PPCPair) == sizeof(PPCFRegister) && alignof(PPCFRegister) == 16);

// ---- arithmetic
inline PPCPair ppc_ps_single(PPCHalves v) { return __builtin_convertvector(__builtin_convertvector(v, PPCSingles), PPCHalves); }
inline PPCPair ppc_ps_add(PPCPair a, PPCPair b) { return ppc_ps_single(a.v + b.v); }
inline PPCPair ppc_ps_sub(PPCPair a, PPCPair b) { return ppc_ps_single(a.v - b.v); }
inline PPCPair ppc_ps_mul(PPCPair a, PPCPair c) { return ppc_ps_single(a.v * c.v); }
inline PPCPair ppc_ps_div(PPCPair a, PPCPair b) { return ppc_ps_single(a.v / b.v); }
// One half of C for both: ps_muls0 is ppc_ps_mul(a, ppc_ps_both0(c)), and so ps_muls1, ps_madds0 and ps_madds1.
inline PPCPair ppc_ps_both0(PPCPair c) { return __builtin_shufflevector(c.v, c.v, 0, 0); }
inline PPCPair ppc_ps_both1(PPCPair c) { return __builtin_shufflevector(c.v, c.v, 1, 1); }
inline PPCPair ppc_ps_sum0(PPCPair a, PPCPair c, PPCPair b) { return {ppc_single(a.v[0] + b.v[1]), c.v[1]}; }
inline PPCPair ppc_ps_sum1(PPCPair a, PPCPair c, PPCPair b) { return {c.v[0], ppc_single(a.v[0] + b.v[1])}; }

// a * c + b in double. The product of two singles fits a double, so without a fused instruction the two steps round as often as one: once.
inline PPCHalves ppc_multiply_add(PPCHalves a, PPCHalves c, PPCHalves b) {
#if defined(__FMA__) || defined(__aarch64__) || defined(_M_ARM64)
    return simde_mm_fmadd_pd(a, c, b);
#else
    return a * c + b;
#endif
}
// ppc_maybe_halfway of float.h for either half, in four instructions: the low word is exactly half of the last bit of a single, or the high word is that of a denormal
// single. Both are ranges, and adding a number moves each of them to the lowest signed integers.
inline bool ppc_any_halfway(PPCHalves r) {
    const PPCHalfWords keep = {0x1FFFFFFFu, 0x7FFFFFFFu, 0x1FFFFFFFu, 0x7FFFFFFFu};
    const PPCHalfWords move = {0x70000000u, 0x49700000u, 0x70000000u, 0x49700000u};                          // 0x10000000 and 0x36900000 (2^-150) become 0x80000000
    const PPCHalfInts end = {int32_t(0x80000001u), int32_t(0x81800001u), int32_t(0x80000001u), int32_t(0x81800001u)};
    const PPCHalfInts there = reinterpret_cast<PPCHalfInts>((reinterpret_cast<PPCHalfWords>(r) & keep) + move) < end;
#if defined(__x86_64__) || defined(_M_X64)
    return simde_mm_movemask_ps(reinterpret_cast<simde__m128>(there)) != 0;
#else
    const PPCHalfBits any = reinterpret_cast<PPCHalfBits>(there);
    return (any[0] | any[1]) != 0;
#endif
}
// The rare cases are calls, so that the ordinary one stays small. `const` says that they touch no memory: the registers around them need not go to the context.
[[gnu::noinline, gnu::cold, gnu::const]] inline PPCHalves ppc_settle_halves(PPCHalves a, PPCHalves c, PPCHalves b, PPCHalves r) {
    for (int h = 0; h < 2; ++h) if (ppc_maybe_halfway(r[h])) r[h] = ppc_settle_madd(a[h], c[h], b[h], r[h]);
    return r;
}
[[gnu::always_inline]] inline PPCPair ppc_ps_madd(PPCPair a, PPCPair c, PPCPair b) {
    PPCHalves r = ppc_multiply_add(a.v, c.v, b.v);
    if (ppc_any_halfway(r)) [[unlikely]] r = ppc_settle_halves(a.v, c.v, b.v, r);
    return ppc_ps_single(r);
}
[[gnu::always_inline]] inline PPCPair ppc_ps_msub(PPCPair a, PPCPair c, PPCPair b) { return ppc_ps_madd(a, c, -b.v); }
inline PPCPair ppc_ps_quick_madd(PPCPair a, PPCPair c, PPCPair b) { return ppc_ps_single(a.v * c.v + b.v); }  // fused_madd = false: the sum is rounded twice
inline PPCPair ppc_ps_quick_msub(PPCPair a, PPCPair c, PPCPair b) { return ppc_ps_single(a.v * c.v - b.v); }
inline PPCPair ppc_ps_negate(PPCPair p) {                               // after the rounding, as ppc_negate
#if defined(__x86_64__) || defined(_M_X64)
    __asm__("" : "+x"(p.v));
#else
    __asm__("" : "+w"(p.v));
#endif
    return -p.v;
}

inline PPCPair ppc_ps_res(PPCPair b) { return {ppc_fres_750(b.v[0]), ppc_fres_750(b.v[1])}; }
// frsqrte with the fraction cut to that of a single. The exponent of the first half keeps the range it has.
inline double ppc_cut_fraction(double v) { return ppc_double(ppc_bits(v) & ~0x1FFFFFFFull); }
inline PPCPair ppc_ps_rsqrte(PPCPair b) { return {ppc_cut_fraction(ppc_frsqrte_750(b.v[0])), ppc_cut_fraction(ppc_frsqrte_750(b.v[1]))}; }
inline PPCPair ppc_ps_quick_res(PPCPair b) { return ppc_ps_single(PPCHalves{1, 1} / b.v); }                   // exact_estimates = false
inline PPCPair ppc_ps_quick_rsqrte(PPCPair b) { const PPCHalves root = simde_mm_sqrt_pd(b.v); return ppc_ps_single(PPCHalves{1, 1} / root); }

// ---- moves: bits, whatever they mean
inline PPCPair ppc_ps_neg(PPCPair b) { return -b.v; }
inline PPCPair ppc_ps_abs(PPCPair b) { return reinterpret_cast<PPCHalves>(reinterpret_cast<PPCHalfBits>(b.v) & PPCHalfBits{~kPpcSign, ~kPpcSign}); }
inline PPCPair ppc_ps_nabs(PPCPair b) { return reinterpret_cast<PPCHalves>(reinterpret_cast<PPCHalfBits>(b.v) | PPCHalfBits{kPpcSign, kPpcSign}); }
inline PPCPair ppc_ps_sel(PPCPair a, PPCPair c, PPCPair b) { return (a.v >= PPCHalves{0, 0}) ? c.v : b.v; }     // -0 counts as 0, a NaN as less
template <int First, int Second> inline PPCPair ppc_ps_merge(PPCPair a, PPCPair b) { return __builtin_shufflevector(a.v, b.v, First, 2 + Second); }

// ---- to the last bit. Of a register that was written by a double-precision instruction the first half is no single. Arithmetic takes it as it is; what only moves it
// rounds it on the way to a first half and cuts it on the way to a second one, which has no room for more (measured: ppc750cl.s).
inline double ppc_to_first(const PPCContext750& ctx, double v) {
    if (ppc_bits(ppc_from_single(ppc_to_single(v))) == ppc_bits(v)) return v;                                 // a single already; a signalling NaN stays one
    return v == v ? ppc_last_single(ctx, v) : ppc_cut_fraction(v);
}
inline double ppc_to_second(double v) {
    const uint64_t d = ppc_bits(v), sign = d & kPpcSign;
    const uint32_t exponent = uint32_t(d >> 52) & 0x7FF;
    if (exponent > 1150 && exponent < 2047) return ppc_double(sign | 0x47EFFFFFE0000000ull);                  // beyond every single: the largest
    if (exponent < 874 && d << 1) return ppc_double(sign | kPpcSmallestSingle);                               // below every single: the smallest that is not denormal
    return ppc_from_single(ppc_to_single(v));
}
inline PPCPair ppc_exact_ps_move(const PPCContext750& ctx, PPCPair b) { return {ppc_to_first(ctx, b.v[0]), b.v[1]}; }
template <int First, int Second> inline PPCPair ppc_exact_ps_merge(const PPCContext750& ctx, PPCPair a, PPCPair b) {
    return {First ? a.v[1] : ppc_to_first(ctx, a.v[0]), Second ? b.v[1] : ppc_to_second(b.v[0])};
}
inline PPCPair ppc_exact_ps_add(const PPCContext750& ctx, PPCPair a, PPCPair b) { return {ppc_exact_fadds(ctx, a.v[0], b.v[0]), ppc_exact_fadds(ctx, a.v[1], b.v[1])}; }
inline PPCPair ppc_exact_ps_sub(const PPCContext750& ctx, PPCPair a, PPCPair b) { return {ppc_exact_fsubs(ctx, a.v[0], b.v[0]), ppc_exact_fsubs(ctx, a.v[1], b.v[1])}; }
inline PPCPair ppc_exact_ps_mul(const PPCContext750& ctx, PPCPair a, PPCPair c) { return {ppc_exact_fmuls(ctx, a.v[0], c.v[0]), ppc_exact_fmuls(ctx, a.v[1], c.v[1])}; }
inline PPCPair ppc_exact_ps_div(const PPCContext750& ctx, PPCPair a, PPCPair b) { return {ppc_exact_fdivs(ctx, a.v[0], b.v[0]), ppc_exact_fdivs(ctx, a.v[1], b.v[1])}; }
inline PPCPair ppc_exact_ps_sum0(const PPCContext750& ctx, PPCPair a, PPCPair c, PPCPair b) { return {ppc_exact_fadds(ctx, a.v[0], b.v[1]), c.v[1]}; }
inline PPCPair ppc_exact_ps_sum1(const PPCContext750& ctx, PPCPair a, PPCPair c, PPCPair b) { return {ppc_to_first(ctx, c.v[0]), ppc_exact_fadds(ctx, a.v[0], b.v[1])}; }
template <bool Subtract, bool Negate> inline PPCPair ppc_exact_ps_madd(const PPCContext750& ctx, PPCPair a, PPCPair c, PPCPair b) {
    return {ppc_exact_fmadds<Subtract, Negate>(ctx, a.v[0], c.v[0], b.v[0]), ppc_exact_fmadds<Subtract, Negate>(ctx, a.v[1], c.v[1], b.v[1])};
}

// ---- singles in memory. A load moves bits, so a signalling NaN and a denormal number come through in any mode of the host; a store cuts what a single has no place for
// and makes a denormal number 0 with its sign (measured), whatever NI says. Two singles are one 64-bit number, the first of them in its high half.
[[gnu::noinline, gnu::cold, gnu::const]] inline PPCPair ppc_from_odd_singles(uint64_t both) { return {ppc_from_single(uint32_t(both >> 32)), ppc_from_single(uint32_t(both))}; }
inline uint32_t ppc_to_stored_single(double v) {
    const uint64_t d = ppc_bits(v);
    if ((uint32_t(d >> 52) & 0x7FF) <= 896) return uint32_t(d >> 32) & 0x80000000u;
    return (uint32_t(d >> 32) & 0xC0000000u) | (uint32_t(d >> 29) & 0x3FFFFFFFu);
}
[[gnu::noinline, gnu::cold, gnu::const]] inline uint64_t ppc_to_odd_singles(PPCHalves v) { return uint64_t(ppc_to_stored_single(v[0])) << 32 | ppc_to_stored_single(v[1]); }

// Two values of a type as lanes, and as the number that ppc_load gives. The number is turned back into the bytes of the memory first, which undoes the turn of the load.
template <class T> struct PPCTwo {
    typedef T Lanes __attribute__((vector_size(2 * sizeof(T))));
    typedef uint8_t Bytes __attribute__((vector_size(2 * sizeof(T))));
    using Number = ppc_word_of<2 * sizeof(T)>;
    static Bytes turned(Bytes b) {
        if constexpr (sizeof(T) == 4) return __builtin_shufflevector(b, b, 3, 2, 1, 0, 7, 6, 5, 4);
        else if constexpr (sizeof(T) == 2) return __builtin_shufflevector(b, b, 1, 0, 3, 2);
        else return b;
    }
    static Lanes lanes(typename Number::type n) {
        n = Number::swap(n);
        Bytes b;
        std::memcpy(&b, &n, sizeof b);
        b = turned(b);
        Lanes l;
        std::memcpy(&l, &b, sizeof l);
        return l;
    }
    static typename Number::type number(Lanes l) {
        Bytes b;
        std::memcpy(&b, &l, sizeof b);
        b = turned(b);
        typename Number::type n;
        std::memcpy(&n, &b, sizeof n);
        return Number::swap(n);
    }
};
inline PPCPair ppc_from_singles(uint64_t both) {
    const PPCSingles two = PPCTwo<float>::lanes(both);
    const PPCHalves v = __builtin_convertvector(two, PPCHalves);
#if defined(__x86_64__) || defined(_M_X64)
    if (__builtin_isunordered(v[0], v[1])) [[unlikely]] return ppc_from_odd_singles(both);                    // FPSCR[NI] does not reach operands here
#else
    typedef uint32_t Words __attribute__((vector_size(8)));
    const Words twice = reinterpret_cast<Words>(two) + reinterpret_cast<Words>(two);                          // the sign goes
    const Words odd = reinterpret_cast<Words>(twice + Words{0x00FFFFFFu, 0x00FFFFFFu} < Words{0x01FFFFFFu, 0x01FFFFFFu}) & reinterpret_cast<Words>(twice != Words{0, 0});
    if (reinterpret_cast<uint64_t>(odd)) [[unlikely]] return ppc_from_odd_singles(both);                      // a NaN or a denormal number
#endif
    return v;
}
inline uint64_t ppc_to_singles(PPCPair p) {
    typedef int32_t Ints __attribute__((vector_size(8)));
    const PPCSingles two = __builtin_convertvector(p.v, PPCSingles);
    const PPCHalfBits lost = reinterpret_cast<PPCHalfBits>(__builtin_convertvector(two, PPCHalves)) ^ reinterpret_cast<PPCHalfBits>(p.v);
    if (lost[0] | lost[1]) [[unlikely]] return ppc_to_odd_singles(p.v);
    const Ints words = reinterpret_cast<Ints>(two), magnitude = words & Ints{INT32_MAX, INT32_MAX};
    const Ints kept = reinterpret_cast<Ints>(magnitude > Ints{0x7FFFFF, 0x7FFFFF}) | Ints{INT32_MIN, INT32_MIN};
    return PPCTwo<float>::number(reinterpret_cast<PPCSingles>(words & kept));
}

// ---- between a register and the number that lies in memory: one value of the type T, or two
template <class T, bool One> using PPCQuantised = typename ppc_word_of<(One ? 1 : 2) * sizeof(T)>::type;
inline double ppc_power_of_two(int e) { return ppc_double(uint64_t(1023 + e) << 52); }

template <class T, bool One> [[gnu::always_inline]] inline PPCPair ppc_dequantise(PPCQuantised<T, One> n, int scale) {
    if constexpr (std::is_same_v<T, float>) {
        if constexpr (One) return {ppc_from_single(n), 1.0};
        else return ppc_from_singles(n);
    } else {
        const double factor = ppc_power_of_two(-scale);
        if constexpr (One) return {double(T(n)) * factor, 1.0};
        else return __builtin_convertvector(PPCTwo<T>::lanes(n), PPCHalves) * PPCHalves{factor, factor};
    }
}
// A NaN counts as infinite, with its sign (measured).
inline double ppc_nan_to_infinity(double v) { return v == v ? v : ppc_double((ppc_bits(v) & kPpcSign) | kPpcInfinity); }
template <class T, bool One> [[gnu::always_inline]] inline PPCQuantised<T, One> ppc_quantise(PPCPair p, int scale) {
    if constexpr (std::is_same_v<T, float>) {
        if constexpr (One) return ppc_to_stored_single(p.v[0]);
        else return ppc_to_singles(p);
    } else {
        constexpr double low = double((std::numeric_limits<T>::min)()), high = double((std::numeric_limits<T>::max)());
        const double factor = ppc_power_of_two(scale);
        if constexpr (One) {
            double v = ppc_nan_to_infinity(p.v[0]) * factor;
            v = v < high ? v : high;
            v = v > low ? v : low;
            return PPCQuantised<T, One>(T(int32_t(v)));
        } else {
            typedef int32_t Ints __attribute__((vector_size(8)));
            PPCHalves v = p.v;
            if (__builtin_isunordered(v[0], v[1])) [[unlikely]] v = PPCHalves{ppc_nan_to_infinity(v[0]), ppc_nan_to_infinity(v[1])};
            const PPCHalves lowest = {low, low}, highest = {high, high};
            v = v * PPCHalves{factor, factor};
            v = v < highest ? v : highest;
            v = v > lowest ? v : lowest;
            return PPCTwo<T>::number(__builtin_convertvector(__builtin_convertvector(v, Ints), typename PPCTwo<T>::Lanes));
        }
    }
}

// ---- memory. A pair is one access of twice the size, as on the consoles: a hook gets it whole, and the write-gather pipe both values. It may lie at a multiple of the
// size of one value only, where ARM64's ordered instructions fault, so what orders it is a barrier. Pipe: the address of the write-gather pipe, 0 when there is none.
template <class N, uint32_t Slow, bool Ordered> [[gnu::always_inline]] inline N ppc_psq_fetch(PPCContext750& ctx, uint8_t* base, uint32_t address) {
    const N n = ppc_load<N, Slow, false>(ctx, base, address);
    if constexpr (Ordered) std::atomic_thread_fence(std::memory_order_acquire);
    return n;
}
template <class N, uint32_t Slow, bool Ordered, uint32_t Pipe> [[gnu::always_inline]] inline void ppc_psq_put(PPCContext750& ctx, uint8_t* base, uint32_t address, N n) {
    if constexpr (Pipe != 0)
        if ((Slow == 0 || Pipe < Slow || address >= Slow) && (address & ~31u) == (Pipe & ~31u)) [[unlikely]] return ppc_pipe<N>(ctx, base, n);
    if constexpr (Ordered) std::atomic_thread_fence(std::memory_order_release);
    ppc_store<N, Slow, false>(ctx, base, address, n);
}
template <class T, bool One, uint32_t Slow, bool Ordered> [[gnu::always_inline]] inline PPCPair ppc_psq_load_as(PPCContext750& ctx, uint8_t* base, uint32_t address, int scale) {
    return ppc_dequantise<T, One>(ppc_psq_fetch<PPCQuantised<T, One>, Slow, Ordered>(ctx, base, address), scale);
}
template <class T, bool One, uint32_t Slow, bool Ordered, uint32_t Pipe>
[[gnu::always_inline]] inline void ppc_psq_store_as(PPCContext750& ctx, uint8_t* base, uint32_t address, PPCPair p, int scale) {
    ppc_psq_put<PPCQuantised<T, One>, Slow, Ordered, Pipe>(ctx, base, address, ppc_quantise<T, One>(p, scale));
}

// ---- a GQR that is read at run time. The types 1, 2 and 3 are invalid; they do what 0 does.
inline int ppc_load_scale(uint32_t gqr) { return int32_t(gqr << 2) >> 26; }
inline int ppc_store_scale(uint32_t gqr) { return int32_t(gqr << 18) >> 26; }
template <bool One, uint32_t Slow, bool Ordered> [[gnu::noinline]] PPCPair ppc_psq_load(PPCContext750& ctx, uint8_t* base, uint32_t address, uint32_t gqr) {
    const int scale = ppc_load_scale(gqr);
    switch (gqr >> 16 & 7) {
        case 4: return ppc_psq_load_as<uint8_t, One, Slow, Ordered>(ctx, base, address, scale);
        case 5: return ppc_psq_load_as<uint16_t, One, Slow, Ordered>(ctx, base, address, scale);
        case 6: return ppc_psq_load_as<int8_t, One, Slow, Ordered>(ctx, base, address, scale);
        case 7: return ppc_psq_load_as<int16_t, One, Slow, Ordered>(ctx, base, address, scale);
        default: return ppc_psq_load_as<float, One, Slow, Ordered>(ctx, base, address, 0);
    }
}
// `put` gets the number, whose type says its width.
template <bool One, class F> [[gnu::always_inline]] inline void ppc_quantised(PPCPair p, uint32_t gqr, F put) {
    const int scale = ppc_store_scale(gqr);
    switch (gqr & 7) {
        case 4: return put(ppc_quantise<uint8_t, One>(p, scale));
        case 5: return put(ppc_quantise<uint16_t, One>(p, scale));
        case 6: return put(ppc_quantise<int8_t, One>(p, scale));
        case 7: return put(ppc_quantise<int16_t, One>(p, scale));
        default: return put(ppc_quantise<float, One>(p, 0));
    }
}
template <bool One, uint32_t Slow, bool Ordered, uint32_t Pipe> [[gnu::noinline]] void ppc_psq_store(PPCContext750& ctx, uint8_t* base, uint32_t address, PPCPair p, uint32_t gqr) {
    ppc_quantised<One>(p, gqr, [&](auto n) { ppc_psq_put<decltype(n), Slow, Ordered, Pipe>(ctx, base, address, n); });
}
template <bool One> [[gnu::noinline]] void ppc_psq_pipe(PPCContext750& ctx, uint8_t* base, PPCPair p, uint32_t gqr) {
    ppc_quantised<One>(p, gqr, [&](auto n) { ppc_pipe<decltype(n)>(ctx, base, n); });
}
// GQR0 is 0 by every compiler's convention, so what goes through it is written out in place for floats; the others are a call.
template <bool One, uint32_t Slow, bool Ordered> [[gnu::always_inline]] inline PPCPair ppc_psq_load_float(PPCContext750& ctx, uint8_t* base, uint32_t address, uint32_t gqr) {
    if (!(gqr & 0x70000u)) [[likely]] return ppc_psq_load_as<float, One, Slow, Ordered>(ctx, base, address, 0);
    return ppc_psq_load<One, Slow, Ordered>(ctx, base, address, gqr);
}
template <bool One, uint32_t Slow, bool Ordered, uint32_t Pipe>
[[gnu::always_inline]] inline void ppc_psq_store_float(PPCContext750& ctx, uint8_t* base, uint32_t address, PPCPair p, uint32_t gqr) {
    if (!(gqr & 7u)) [[likely]] return ppc_psq_store_as<float, One, Slow, Ordered, Pipe>(ctx, base, address, p, 0);
    ppc_psq_store<One, Slow, Ordered, Pipe>(ctx, base, address, p, gqr);
}

}  // namespace nue::legacy::ppc

// w: the instruction's W, 1 for a single value. pipe: the address of the write-gather pipe (gather_pipe), or 0. type: float, uint8_t, uint16_t, int8_t, int16_t.
#define PPC_PSQ_LOAD(w, gqr, a) ::nue::legacy::ppc::ppc_psq_load<(w) != 0, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), gqr)
#define PPC_PSQ_LOAD_FLOAT(w, gqr, a) ::nue::legacy::ppc::ppc_psq_load_float<(w) != 0, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), gqr)
#define PPC_PSQ_LOAD_AS(type, scale, w, a) ::nue::legacy::ppc::ppc_psq_load_as<type, (w) != 0, PPC_SLOW_ABOVE, PPC_ORDERED>(ctx, base, uint32_t(a), scale)
#define PPC_PSQ_STORE(w, gqr, pipe, a, v) ::nue::legacy::ppc::ppc_psq_store<(w) != 0, PPC_SLOW_ABOVE, PPC_ORDERED, pipe>(ctx, base, uint32_t(a), v, gqr)
#define PPC_PSQ_STORE_FLOAT(w, gqr, pipe, a, v) ::nue::legacy::ppc::ppc_psq_store_float<(w) != 0, PPC_SLOW_ABOVE, PPC_ORDERED, pipe>(ctx, base, uint32_t(a), v, gqr)
#define PPC_PSQ_STORE_AS(type, scale, w, pipe, a, v) ::nue::legacy::ppc::ppc_psq_store_as<type, (w) != 0, PPC_SLOW_ABOVE, PPC_ORDERED, pipe>(ctx, base, uint32_t(a), v, scale)
// Stores that are proved to go to the pipe: PPC_PIPE_U32(PPC_PSQ_VALUE(int16_t, 8, 0, ctx.f3)), and through a GQR that is not known
#define PPC_PSQ_VALUE(type, scale, w, v) ::nue::legacy::ppc::ppc_quantise<type, (w) != 0>(v, scale)
#define PPC_PSQ_PIPE(w, gqr, v) ::nue::legacy::ppc::ppc_psq_pipe<(w) != 0>(ctx, base, v, gqr)
