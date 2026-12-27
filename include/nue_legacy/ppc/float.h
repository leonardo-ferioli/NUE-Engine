// Scalar floating point where the processor and the host differ. Written for the generated code (code.h includes it); the bridges and the paired singles use it
// too. Owner: package ppc-float. Compile with -ffp-contract=off: what the guest did not fuse must not be fused.
//
//   ppc_from_single, ppc_to_single     lfs, stfs: bits, whatever mode the host is in
//   ppc_single                         one rounding to single
//   ppc_fmadd, ppc_fmadds              a * c + b, rounded once
//   ppc_exact_*                        the same operations to the last bit: NaNs, operands that are no singles (option exact_single)
//   ppc_fres_*, ppc_frsqrte_*          the estimates of each processor
//   ppc_round, ppc_to_word ...         conversions to integers
//   ppc_read_fpscr, ppc_write_fpscr    FPSCR. A bridge that starts a thread with an FPSCR of the system's writes it with ppc_write_fpscr(ctx, value, ~0u)
//
// "750" stands for the family of GameCube, Wii and Wii U. What tests/legacy/ppc/float/README.md lists as different from the consoles is not repeated here.
#pragma once
#include "nue_legacy/ppc/context.h"

#include <type_traits>

namespace nue::legacy::ppc {

inline constexpr uint64_t kPpcSign = 0x8000000000000000ull, kPpcInfinity = 0x7FF0000000000000ull, kPpcFraction = 0x000FFFFFFFFFFFFFull;
inline constexpr uint64_t kPpcNaN = 0x7FF8000000000000ull;              // what an invalid operation gives. The one of x86-64 has the sign set
inline uint64_t ppc_bits(double v) { uint64_t d; std::memcpy(&d, &v, sizeof d); return d; }
inline double ppc_double(uint64_t d) { double v; std::memcpy(&v, &d, sizeof v); return v; }
template <class C> inline constexpr bool kPpcIsCell = std::is_same_v<C, PPCContextCell>;

// ---- lfs and stfs move a number from one format to the other; they do not compute. A conversion by the host quiets a signalling NaN and, while it flushes denormal
// numbers, loses them: both go by hand.
inline double ppc_from_single(uint32_t w) {
    if ((((w & 0x7F800000u) + 0x00800000u) & 0x7F000000u) == 0 && (w & 0x007FFFFFu)) [[unlikely]] {          // an exponent of 0 or 255, and a fraction
        const uint64_t sign = uint64_t(w & 0x80000000u) << 32, fraction = w & 0x007FFFFFu;
        if (w & 0x7F800000u) return ppc_double(sign | kPpcInfinity | fraction << 29);
        const int up = __builtin_clz(uint32_t(fraction)) - 8;                                                // to where an ordinary number has its first bit
        return ppc_double(sign | uint64_t(897 - up) << 52 | ((fraction << up) & 0x007FFFFFu) << 29);
    }
    float f;
    std::memcpy(&f, &w, sizeof f);
    return double(f);
}
// A double that no single can hold is cut, not rounded: the architecture says which bits are stored.
inline uint32_t ppc_to_single(double value) {
    const uint64_t d = ppc_bits(value);
    const uint32_t exponent = uint32_t(d >> 52) & 0x7FF;
    if (exponent - 874u <= 22u) [[unlikely]]                                                                 // a denormal single
        return (uint32_t(d >> 32) & 0x80000000u) | uint32_t(((d & kPpcFraction) | 1ull << 52) >> (926 - exponent));
    return (uint32_t(d >> 32) & 0xC0000000u) | (uint32_t(d >> 29) & 0x3FFFFFFFu);
}

// ---- arithmetic. fadds and its like: the operation in double, then this. For operands that are singles that is as good as one rounding.
inline double ppc_single(double value) { return double(float(value)); }
// fnmadd and its like change the sign after rounding. The compilers have instructions that do it before, which is another zero and another direction of rounding.
inline double ppc_negate(double v) {
#if defined(__x86_64__) || defined(_M_X64)
    __asm__("" : "+x"(v));
#else
    __asm__("" : "+w"(v));
#endif
    return -v;
}
inline double ppc_sqrt(double v) { return simde_mm_cvtsd_f64(simde_mm_sqrt_sd(simde_mm_setzero_pd(), simde_mm_set_sd(v))); }

// Two roundings of a * c + b, to double and then to single, give another single than one does when the first ends exactly between two singles: the second no longer
// knows on which side the sum was. `rest` says it (its sign is that of the sum less r), and the double moves one step to that side.
// It does so too when r is the smallest single that is not denormal, because what is less than that may have to become 0.
inline constexpr uint64_t kPpcSmallestSingle = 897ull << 52;
inline bool ppc_maybe_halfway(double r) {                               // or a denormal single, whose halves are elsewhere
    const uint64_t d = ppc_bits(r);
    return (d & 0x1FFFFFFFu) == 0x10000000u || (d << 1) - 1 < kPpcSmallestSingle << 1;
}
inline double ppc_settle(double r, double rest) {
    const uint64_t d = ppc_bits(r);
    const uint32_t exponent = uint32_t(d >> 52) & 0x7FF;
    if (exponent < 873 || rest == 0) return r;                          // less than half of the smallest single of all
    const uint32_t below = exponent >= 897 ? 29 : 926 - exponent;       // bits under the last one of the single
    const bool halfway = (((d & kPpcFraction) | 1ull << 52) & ((1ull << below) - 1)) == 1ull << (below - 1);
    if (!halfway && (d & ~kPpcSign) != kPpcSmallestSingle) return r;
    return ppc_double((rest > 0) == (r > 0) ? d + 1 : d - 1);
}
// a + b - s for the s that is a + b rounded: exact when the host rounds to nearest. In the other modes one rounding after another is as good as one.
inline double ppc_sum_rest(double a, double b, double s) {
    const double z = s - a, rest = (a - (s - z)) + (b - z);
    if (rest != 0) return rest;
    return s == a ? b : s == b ? a : 0;                                 // so small that the host flushed it
}
[[gnu::noinline]] inline double ppc_settle_madd(double a, double c, double b, double r) {
    const double p = a * c, q = __builtin_fma(a, c, -p);                // a * c = p + q
    const double s = p + b, e = ppc_sum_rest(p, b, s);                  // p + b = s + e
    const double x = e + q, y = ppc_sum_rest(e, q, x);                  // e + q = x + y
    double rest = (s - r) + x;
    if (rest == 0) rest = y;
    if (rest == 0 && r == b && a != 0 && c != 0) rest = (a < 0) == (c < 0) ? 1 : -1;                         // a product too small for a double
    return ppc_settle(r, rest);
}
inline double ppc_fmadd(double a, double c, double b) { return __builtin_fma(a, c, b); }
inline double ppc_fmadds(double a, double c, double b) {
    double r = __builtin_fma(a, c, b);
    if (ppc_maybe_halfway(r)) [[unlikely]] r = ppc_settle_madd(a, c, b, r);
    return ppc_single(r);
}

// ---- the same to the last bit (exact_single). An invalid operation gives a positive quiet NaN, and one with NaNs the first of them, made quiet, in the order A, B, C.
inline double ppc_quiet(double v) { return ppc_double(ppc_bits(v) | 0x0008000000000000ull); }
[[gnu::noinline, gnu::cold]] inline double ppc_nan(double a, double b, double c = 0) {
    return a != a ? ppc_quiet(a) : b != b ? ppc_quiet(b) : c != c ? ppc_quiet(c) : ppc_double(kPpcNaN);
}
// The 750 family multiplies by 25 bits of C, rounded up from the half in every mode. The exponent has more room in there than in a double, so what would become
// infinite gives a factor of 2 to A.
inline void ppc_cut_factor(double& a, double& c) {
    const uint64_t d = ppc_bits(c), fraction = d & kPpcFraction;
    if (!(d & 0x0FFFFFFFu) || (d & kPpcInfinity) == kPpcInfinity) return;                                    // as in every single
    const int first = d & kPpcInfinity || !fraction ? 52 : 63 - __builtin_clzll(fraction);
    if (first < 25) return;
    const uint64_t unit = 1ull << (first - 24), cut = (d & ~(unit - 1)) + (d & (unit >> 1) ? unit : 0);
    if ((cut & kPpcInfinity) != kPpcInfinity) { c = ppc_double(cut); return; }
    c = ppc_double((d & kPpcSign) | 0x7FE0000000000000ull);
    const uint64_t t = ppc_bits(a);
    if (!(t & kPpcInfinity)) a = ppc_double((t & kPpcSign) | (t & kPpcFraction) << 1);                       // twice a denormal number, which the host may be flushing
    else if (a > -0x1p1022 && a < 0x1p1022) a *= 2;                     // with a larger A no B can bring the product back
}
// The Cell's single-precision instructions do not take numbers of 2^128 and more: they give a NaN, also when the result would fit (measured: cell-ppu.s).
inline bool ppc_wide(double v) { return (uint32_t(ppc_bits(v) >> 52) & 0x7FFu) - 0x47Fu < 0x380u; }

// The one rounding to single. With FPSCR[NI] the 750 family gives 0 for whatever is denormal before it is rounded; x86-64 looks after.
template <class C> inline double ppc_last_single(const C& ctx, double r) {
    if constexpr (!kPpcIsCell<C>)
        if ((ctx.fpscr.bits & 4) && (ppc_bits(r) & ~kPpcSign) < kPpcSmallestSingle) return ppc_double(ppc_bits(r) & kPpcSign);
    return ppc_single(r);
}
template <class C> inline double ppc_exact_frsp(const C& ctx, double b) { return ppc_last_single(ctx, b); }

template <class C> inline double ppc_exact_fadd(const C&, double a, double b) { const double r = a + b; return r == r ? r : ppc_nan(a, b); }
template <class C> inline double ppc_exact_fsub(const C&, double a, double b) { const double r = a - b; return r == r ? r : ppc_nan(a, b); }
template <class C> inline double ppc_exact_fmul(const C&, double a, double c) { const double r = a * c; return r == r ? r : ppc_nan(a, c); }
template <class C> inline double ppc_exact_fdiv(const C&, double a, double b) { const double r = a / b; return r == r ? r : ppc_nan(a, b); }
template <class C> inline double ppc_exact_fsqrt(const C&, double b) { const double r = ppc_sqrt(b); return r == r ? r : ppc_nan(b, b); }

template <class C> inline double ppc_exact_fadds(const C& ctx, double a, double b) {
    double r = a + b;
    if constexpr (kPpcIsCell<C>) if (ppc_wide(a) || ppc_wide(b)) return ppc_single(ppc_nan(a, b));
    if (r != r) return ppc_single(ppc_nan(a, b));
    if (ppc_maybe_halfway(r)) r = ppc_settle(r, ppc_sum_rest(a, b, r));
    return ppc_last_single(ctx, r);
}
template <class C> inline double ppc_exact_fsubs(const C& ctx, double a, double b) { return b == b ? ppc_exact_fadds(ctx, a, -b) : ppc_single(ppc_nan(a, b)); }
template <class C> inline double ppc_exact_fmuls(const C& ctx, double a, double c) {
    if constexpr (kPpcIsCell<C>) if (ppc_wide(a) || ppc_wide(c)) return ppc_single(ppc_nan(a, c));
    double x = a, y = c;
    if constexpr (!kPpcIsCell<C>) ppc_cut_factor(x, y);
    double r = x * y;
    if (r != r) return ppc_single(ppc_nan(a, c));
    if (ppc_maybe_halfway(r)) r = ppc_settle(r, __builtin_fma(x, y, -r));
    return ppc_last_single(ctx, r);
}
template <class C> inline double ppc_exact_fdivs(const C& ctx, double a, double b) {
    double r = a / b;
    if (r != r) return ppc_single(ppc_nan(a, b));
    if constexpr (kPpcIsCell<C>) if (ppc_wide(a) || ppc_wide(b)) return r;                                   // here it divides as fdiv does, also measured
    if (ppc_maybe_halfway(r)) {
        if (a > -0x1p-700 && a < 0x1p-700) { a *= 0x1p200; b *= 0x1p200; }                                   // room for what is left
        const double rest = __builtin_fma(-r, b, a);
        r = ppc_settle(r, b < 0 ? -rest : rest);
    }
    return ppc_last_single(ctx, r);
}
template <class C> inline double ppc_exact_fsqrts(const C& ctx, double b) {
    double r = ppc_sqrt(b);
    if (r != r) return ppc_single(ppc_nan(b, b));
    if (ppc_maybe_halfway(r)) r = ppc_settle(r, __builtin_fma(-r, r, b));
    return ppc_last_single(ctx, r);
}
// a * c + b, a * c - b, and both with the sign changed at the end, which a NaN keeps.
template <bool Subtract, bool Negate, class C> inline double ppc_exact_fmadd(const C&, double a, double c, double b) {
    const double r = __builtin_fma(a, c, Subtract ? -b : b);
    if (r != r) return ppc_nan(a, b, c);
    return Negate ? ppc_negate(r) : r;
}
template <bool Subtract, bool Negate, class C> inline double ppc_exact_fmadds(const C& ctx, double a, double c, double b) {
    if constexpr (kPpcIsCell<C>) if (ppc_wide(a) || ppc_wide(b) || ppc_wide(c)) return ppc_single(ppc_nan(a, b, c));
    double x = a, y = c;
    if constexpr (!kPpcIsCell<C>) ppc_cut_factor(x, y);
    const double d = Subtract ? -b : b;
    double r = __builtin_fma(x, y, d);
    if (r != r) return ppc_single(ppc_nan(a, b, c));
    if (ppc_maybe_halfway(r)) r = ppc_settle_madd(x, y, d, r);
    r = ppc_last_single(ctx, r);
    return Negate ? ppc_negate(r) : r;
}

// ---- estimates. The 750 family reads 32 pieces of a line each: the value where the piece starts, and how much it falls per step. Numbers from the port of Tekken Tag
// Tournament 2 (MIT), the same as those of Andrew Church's test, which was checked on a console.
struct PPCEstimate { uint32_t start, slope; };
inline constexpr PPCEstimate kPpcFres750[32] = {
    {0x7FF800, 0x3E1}, {0x783800, 0x3A7}, {0x70EA00, 0x371}, {0x6A0800, 0x340}, {0x638800, 0x313}, {0x5D6200, 0x2EA}, {0x579000, 0x2C4}, {0x520800, 0x2A0},
    {0x4CC800, 0x27F}, {0x47CA00, 0x261}, {0x430800, 0x245}, {0x3E8000, 0x22A}, {0x3A2C00, 0x212}, {0x360800, 0x1FB}, {0x321400, 0x1E5}, {0x2E4A00, 0x1D1},
    {0x2AA800, 0x1BE}, {0x272C00, 0x1AC}, {0x23D600, 0x19B}, {0x209E00, 0x18B}, {0x1D8800, 0x17C}, {0x1A9000, 0x16E}, {0x17AE00, 0x15B}, {0x14F800, 0x15B},
    {0x124400, 0x143}, {0x0FBE00, 0x143}, {0x0D3800, 0x12D}, {0x0ADE00, 0x12D}, {0x088400, 0x11A}, {0x065000, 0x11A}, {0x041C00, 0x108}, {0x020C00, 0x106}};
inline constexpr PPCEstimate kPpcFrsqrte750[32] = {                     // first the even exponents
    {0x1A7E800, 0x568}, {0x17CB800, 0x4F3}, {0x1552800, 0x48D}, {0x130C000, 0x435}, {0x10F2000, 0x3E7}, {0x0EFF000, 0x3A2}, {0x0D2E000, 0x365}, {0x0B7C000, 0x32E},
    {0x09E5000, 0x2FC}, {0x0867000, 0x2D0}, {0x06FF000, 0x2A8}, {0x05AB800, 0x283}, {0x046A000, 0x261}, {0x0339800, 0x243}, {0x0218800, 0x226}, {0x0105800, 0x20B},
    {0x3FFA000, 0x7A4}, {0x3C29000, 0x700}, {0x38AA000, 0x670}, {0x3572000, 0x5F2}, {0x3279000, 0x584}, {0x2FB7000, 0x524}, {0x2D26000, 0x4CC}, {0x2AC0000, 0x47E},
    {0x2881000, 0x43A}, {0x2665000, 0x3FA}, {0x2468000, 0x3C2}, {0x2287000, 0x38E}, {0x20C1000, 0x35E}, {0x1F12000, 0x332}, {0x1D79000, 0x30A}, {0x1BF4000, 0x2E6}};
// The Cell's fres: the first 12 bits of the fraction, by 7 bits of the operand. From rexglue-sdk (BSD-3-Clause), for the Xbox 360, whose processor has the same unit.
inline constexpr uint16_t kPpcFresCell[128] = {
    0xFE0, 0xFA1, 0xF63, 0xF26, 0xEEA, 0xEAE, 0xE74, 0xE3C, 0xE00, 0xDC8, 0xD94, 0xD5C, 0xD28, 0xCF0, 0xCC0, 0xC8C,
    0xC58, 0xC28, 0xBF8, 0xBC8, 0xB98, 0xB68, 0xB38, 0xB08, 0xAE0, 0xAB0, 0xA80, 0xA58, 0xA30, 0xA00, 0x9D8, 0x9B0,
    0x980, 0x960, 0x930, 0x910, 0x8E8, 0x8C0, 0x898, 0x870, 0x850, 0x830, 0x800, 0x7E0, 0x7C0, 0x7A0, 0x778, 0x758,
    0x730, 0x710, 0x6F0, 0x6D0, 0x6B0, 0x690, 0x670, 0x650, 0x630, 0x610, 0x5F0, 0x5D8, 0x5C0, 0x5A0, 0x580, 0x560,
    0x540, 0x530, 0x510, 0x4F0, 0x4D8, 0x4C0, 0x4A0, 0x488, 0x470, 0x450, 0x440, 0x420, 0x400, 0x3F0, 0x3D0, 0x3C0,
    0x3A0, 0x390, 0x370, 0x360, 0x340, 0x330, 0x320, 0x300, 0x2F0, 0x2D0, 0x2C0, 0x2B0, 0x290, 0x280, 0x270, 0x250,
    0x240, 0x230, 0x210, 0x200, 0x1F0, 0x1E0, 0x1C0, 0x1B0, 0x1A0, 0x190, 0x170, 0x160, 0x150, 0x140, 0x130, 0x120,
    0x100, 0x0F0, 0x0E0, 0x0D0, 0x0C0, 0x0B0, 0x0A0, 0x090, 0x080, 0x070, 0x060, 0x050, 0x040, 0x030, 0x020, 0x000};

inline double ppc_fres_750(double x) {
    const uint64_t d = ppc_bits(x), sign = d & kPpcSign, fraction = d & kPpcFraction;
    const uint32_t exponent = uint32_t(d >> 52) & 0x7FF;
    if (exponent == 0x7FF) return fraction ? ppc_quiet(x) : ppc_double(sign);
    if (exponent < 895) return ppc_double(sign | (d << 1 ? 0x47EFFFFFE0000000ull : kPpcInfinity));           // too small: the largest single
    if (exponent > 1150) return ppc_double(sign);
    const PPCEstimate& piece = kPpcFres750[fraction >> 47];
    const uint32_t m = piece.start - (piece.slope * (uint32_t(fraction >> 37) & 0x3FF) + 1) / 2;
    if (exponent < 1149) return ppc_double(sign | uint64_t(2045 - exponent) << 52 | uint64_t(m) << 29);
    return ppc_single(ppc_from_single(uint32_t(sign >> 32) | (m | 0x800000u) >> (exponent - 1148)));         // a denormal single, which FPSCR[NI] makes 0
}
inline double ppc_fres_cell(double x) {
    const uint64_t d = ppc_bits(x), sign = d & kPpcSign, fraction = d & kPpcFraction;
    const uint32_t exponent = uint32_t(d >> 52) & 0x7FF;
    if (exponent == 0x7FF) return fraction ? ppc_quiet(x) : ppc_double(sign);
    if (exponent < 895) return ppc_double(sign | kPpcInfinity);
    if (exponent > 1172) return ppc_double(sign);
    return ppc_double(sign | uint64_t(2045 - exponent) << 52 | uint64_t(kPpcFresCell[fraction >> 45]) << 40);
}

// What both processors' frsqrte does alike: false when `result` is it already; else a positive number as an exponent, which goes below 1, and a fraction.
inline bool ppc_frsqrte_operand(double x, int& exponent, uint64_t& fraction, double& result) {
    const uint64_t d = ppc_bits(x);
    exponent = int(d >> 52 & 0x7FF);
    fraction = d & kPpcFraction;
    if (d << 1 == 0) result = ppc_double(d | kPpcInfinity);
    else if (x != x) result = ppc_quiet(x);
    else if (d & kPpcSign) result = ppc_double(kPpcNaN);
    else if (exponent == 0x7FF) result = 0;
    else {
        if (exponent == 0) {
            const int up = __builtin_clzll(fraction) - 11;
            fraction = fraction << up & kPpcFraction;
            exponent = 1 - up;
        }
        return true;
    }
    return false;
}
inline double ppc_frsqrte_750(double x) {
    int exponent;
    uint64_t fraction;
    double result;
    if (!ppc_frsqrte_operand(x, exponent, fraction, result)) return result;
    const PPCEstimate& piece = kPpcFrsqrte750[uint32_t(exponent & 1) << 4 | uint32_t(fraction >> 48)];
    const uint64_t m = piece.start - piece.slope * (uint32_t(fraction >> 37) & 0x7FF);
    return ppc_double(uint64_t(3068 - exponent) >> 1 << 52 | m << 26);
}
inline double ppc_frsqrte_cell(double x) {                              // the table of src/legacy/x360 (ppc_frsqrte), after Xenia
    static constexpr uint8_t table[16] = {241, 216, 192, 168, 152, 136, 128, 112, 96, 76, 60, 48, 32, 24, 16, 8};
    int exponent;
    uint64_t fraction;
    double result;
    if (!ppc_frsqrte_operand(x, exponent, fraction, result)) return result;
    return ppc_double(uint64_t(3068 - exponent) >> 1 << 52 | uint64_t(table[(uint32_t(exponent & 1) << 3 ^ 8) | uint32_t(fraction >> 49)]) << 44);
}

// ---- to integers: what does not fit becomes the nearest number that does, a NaN the lowest one.
inline double ppc_round(double v) { return __builtin_nearbyint(v); }    // in the present mode
// Both cut the fraction off. Written with each host's instruction: from comparisons and a cast clang makes a minimum and a maximum on ARM64, which lose a signalling NaN.
#if defined(__x86_64__) || defined(_M_X64)
inline int32_t ppc_to_word(double v) { return v >= 2147483648.0 ? INT32_MAX : simde_mm_cvttsd_si32(simde_mm_set_sd(v)); }          // gives the lowest number for all that does not fit
inline int64_t ppc_to_doubleword(double v) { return v >= 9223372036854775808.0 ? INT64_MAX : simde_mm_cvttsd_si64(simde_mm_set_sd(v)); }
#else
inline int32_t ppc_to_word(double v) { int32_t n; __asm__("fcvtzs %w0, %d1" : "=r"(n) : "w"(v)); return v == v ? n : INT32_MIN; }  // gives the nearest, and 0 for a NaN
inline int64_t ppc_to_doubleword(double v) { int64_t n; __asm__("fcvtzs %x0, %d1" : "=r"(n) : "w"(v)); return v == v ? n : INT64_MIN; }
#endif
// fctiw and fctiwz of the 750 family: the word, and above it a pattern that says "NaN", with one bit more when a negative number has become 0.
inline uint64_t ppc_word_750(double v) {
    const uint32_t word = uint32_t(ppc_to_word(v));
    return 0xFFF8000000000000ull | (word == 0 ? ppc_bits(v) >> 63 << 32 : 0) | word;
}

// ---- FPSCR. The rounding mode is the host's, NI too on the 750 family; the other bits are what the guest wrote, and no operation sets them. FEX and VX follow from them.
inline constexpr uint32_t kPpcFx = 0x80000000u, kPpcFex = 0x40000000u, kPpcVx = 0x20000000u, kPpcNi = 4;
inline constexpr uint32_t kPpcInvalid = 0x01F80700u, kPpcExceptions = 0x1E000000u | kPpcInvalid;             // VXSNAN ... VXCVI; and OX, UX, ZX, XX
// NI makes a denormal result 0 and leaves operands alone (measured: dolphin-emu/hwtests, ni.cpp). ARM64 can only do both.
#if defined(__x86_64__) || defined(_M_X64)
inline constexpr uint32_t kPpcFlushResults = 0x8000;
#else
inline constexpr uint32_t kPpcFlushResults = 1u << 24;
#endif

template <class C> inline uint32_t ppc_read_fpscr(const C& ctx) {
    using F = PPCFPSCRRegister;
    return (ctx.fpscr.bits & ~3u) | F::kHostToGuest[(ctx.fpscr.csr & F::kRoundMask) >> F::kRoundShift];
}
template <class C> inline void ppc_write_fpscr(C& ctx, uint32_t value, uint32_t mask) {
    using F = PPCFPSCRRegister;
    constexpr uint32_t there = kPpcIsCell<C> ? 0xFFFFF7FBu : 0xFFFFF7FFu;                                    // bit 20 is reserved, and the Cell has no NI
    uint32_t v = ((ppc_read_fpscr(ctx) & ~mask) | (value & mask)) & there & ~(kPpcFex | kPpcVx);
    if (v & kPpcInvalid) v |= kPpcVx;
    if (v >> 22 & v & 0xF8u) v |= kPpcFex;                              // an exception and its enable bit
    ctx.fpscr.bits = v;
    uint32_t csr = (ctx.fpscr.csr & ~F::kRoundMask) | F::kGuestToHost[v & 3];
    if constexpr (!kPpcIsCell<C>) csr = (csr & ~F::kFlushMask) | (v & kPpcNi ? kPpcFlushResults : 0);
    if (csr == ctx.fpscr.csr) return;
    // To the compiler an addition has nothing to do with the control register: it would do one that is there twice only once. So the registers in the context have to be
    // written before this and read again after it. The address is named because a recompiled function says that nobody else reaches the context.
    __asm__ __volatile__("" : : "r"(&ctx) : "memory");
    ctx.fpscr.csr = csr;
    F::setcsr(csr);
    __asm__ __volatile__("" : : "r"(&ctx) : "memory");
}
template <class C> inline void ppc_set_fpscr_bit(C& ctx, uint32_t bit) {                                     // mtfsb1: an exception that is new sets FX
    if ((bit & kPpcExceptions) && !(ctx.fpscr.bits & bit)) bit |= kPpcFx;
    ppc_write_fpscr(ctx, bit, bit);
}
template <class C> inline uint32_t ppc_take_fpscr_field(C& ctx, uint32_t field) {                            // mcrfs: gives four bits and clears the exceptions in them
    const uint32_t shift = 28 - 4 * field, value = ppc_read_fpscr(ctx) >> shift & 15;
    ppc_write_fpscr(ctx, 0, 15u << shift & (kPpcFx | kPpcExceptions));
    return value;
}

}  // namespace nue::legacy::ppc
