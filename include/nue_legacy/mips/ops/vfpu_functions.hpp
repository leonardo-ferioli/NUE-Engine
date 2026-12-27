// Reciprocals, roots, powers, logarithms and angles (in quarter turns: vsin of 1 is the sine of 90 degrees), the constants of vcst, and vrot.
//
// The console works all of them out with one circuit: a table of 128 pieces of the function, and a parabola in each. Its results have 22 bits, the rest is cut off; most are what the function cut off there gives, and
// nearly all others are one step beside it. Its tables have only been published under the GPL (PPSSPP, Core/MIPS/MIPSVFPUUtils.cpp) and are not used here:
//   vrcp, vrsq, vsqrt, vexp2      the host's function in double precision, cut off at 22 bits: 82 to 88 of 100 results have the console's bits, the others are one step beside them
//   vsin, vcos, vasin, vlog2      a parabola in each of 128 pieces too, laid through the function's values (the host's functions, once, when they are first needed) at the piece's begin, middle and end. That is nearer
//                                 to the console than the function itself, above all vasin near 1, where the console is off by up to a fiftieth of a quarter turn. src/legacy/mips/ops_vfpu.md has the numbers
// Everything about the edges (what is infinite, a NaN, which zero, angles beyond the range) is the console's, as PPSSPP's comments describe it. The results are the same on every host and in every rounding mode.
#pragma once

#include "nue_legacy/mips/ops/vfpu_arithmetic.hpp"

#include <cmath>

namespace nue::legacy::mips::ops::vfpu {

// ---------------------------------------------------------------------------------------------------- the function itself
// v, positive and finite, as a single with 22 bits, the rest cut off.
inline uint32_t cut(double v) {
    uint64_t b;
    std::memcpy(&b, &v, sizeof b);
    const int exponent = int(b >> 52 & 0x7FF) - 1023 + 127;
    if (exponent <= 0) return 0;
    if (exponent >= 255) return kInfinity;
    return uint32_t(exponent) << 23 | (uint32_t(b >> 29) & 0x7FFFFCu);
}
inline bool is_small(uint32_t b) { return (b & kInfinity) == 0; }                       // 0, or a number that counts as 0

inline uint32_t rcp_bits(uint32_t b) {
    const uint32_t sign = b & kSign;
    if (is_small(b)) return sign | kInfinity;
    if (is_nan(b)) return sign | kNan;
    if ((b & kMagnitude) == kInfinity) return sign;
    return sign | cut(1.0 / double(number(b & kMagnitude)));
}
inline uint32_t rsq_bits(uint32_t b) {
    if (is_small(b)) return (b & kSign) | kInfinity;
    if (b >> 31) return kSign | kNan;
    if (is_nan(b)) return kNan;
    return b == kInfinity ? 0 : cut(1.0 / std::sqrt(double(number(b))));
}
inline uint32_t sqrt_bits(uint32_t b) {
    if (is_small(b)) return 0;                                                          // of -0 too
    if (b >> 31 || is_nan(b)) return kNan;
    return b == kInfinity ? b : cut(std::sqrt(double(number(b))));
}
inline uint32_t exp2_bits(uint32_t b) {
    const uint32_t m = b & kMagnitude;
    if (is_small(b)) return kOne;
    if (is_nan(b)) return kNan;
    if (b >> 31 ? m >= 0x42FC0000u : m >= 0x43000000u) return b >> 31 ? 0 : kInfinity;  // from -126 down, from 128 up
    // As a whole number of 2^-23, cut off, and for a negative one the next below: 2 to the -1 is not quite a half
    const int exponent = int(m >> 23) - 127;
    const uint32_t digits = (m & 0x7FFFFF) | 0x800000;
    int32_t x = exponent >= 0 ? int32_t(digits << exponent) : exponent < -23 ? 0 : int32_t(digits >> -exponent);
    if (b >> 31) x = -x - 1;
    const uint32_t fraction = uint32_t(x) & 0x7FFFFF;
    return (uint32_t(x) & 0xFF800000u) + (fraction ? cut(std::exp2(double(fraction) * 0x1p-23)) : kOne);
}

// ---------------------------------------------------------------------------------------------------- the parabolas
// A piece k covers the arguments from k / 128 to (k + 1) / 128. Its result is a whole number of 2^(exponent - 150): begin + slope * x / 2^17 + bend * q / 2^9, where x is the lower 16 bits of the argument and q the square
// of its distance from the middle, both ends at 1024. `bend` has 10 bits, and what the function asks for near asin(1) does not fit.
struct Piece { int32_t begin, slope, bend, exponent; };
struct Curve { Piece piece[128]; };

inline int32_t on(const Curve& curve, uint32_t argument) {                              // 0 to 2^23 - 1
    const Piece& p = curve.piece[argument >> 16];
    const uint32_t x = argument & 0xFFFF;
    const int32_t far_from = int32_t(x >> 6) - 512;
    return p.begin + int32_t(int64_t(p.slope) * int32_t(x) >> 17) + (p.bend * ((far_from * far_from + 255) >> 8) >> 9);
}

namespace detail {
// `exponent` of a piece: of the power of 2 below the function at the piece's begin, or always the same one.
template <class F> inline Curve curve_of(F f, bool cut_bend, int always) {
    Curve out = {};
    for (int k = 0; k < 128; ++k) {
        const double first = f(k / 128.0), middle = f((k + 0.5) / 128.0), last = f((k + 1) / 128.0);
        const int exponent = always ? always : 127 + (first == 1.0 ? -1 : std::ilogb(first));
        const double unit = std::ldexp(1.0, 150 - exponent);
        const double ends = (first + last - 2 * middle) * unit;
        const double exact = ends / 4;
        int32_t bend = int32_t(cut_bend ? std::trunc(exact) : std::floor(exact + 0.5)) & 0x3FF;
        if (bend & 0x200) bend -= 0x400;
        out.piece[k] = {int32_t(std::floor(first * unit - 2 * bend + 0.5)), int32_t(std::floor((last - first) * unit / 2 + 0.5)) * 4, bend, exponent};
    }
    return out;
}
inline constexpr double kQuarter = 1.5707963267948966;                                  // radians
}  // namespace detail

// The console's table of the sine runs from the quarter turn down.
inline const Curve& sine_curve() {
    static const Curve curve = detail::curve_of([](double x) { return std::sin(detail::kQuarter * (1 - x)); }, false, 0);
    return curve;
}
inline const Curve& arcsine_curve() {                                                   // the first piece has no power of 2 below its begin: it is the function's slope at 0
    static const Curve curve = [] {
        Curve c = detail::curve_of([](double x) { return x <= 0 ? 0x1p-8 : std::asin(x) / detail::kQuarter; }, true, 0);
        c.piece[0] = {0, int32_t(std::floor(std::asin(1 / 128.0) / detail::kQuarter * 0x1p31 / 2 + 0.5)) * 4, 0, 119};
        return c;
    }();
    return curve;
}
inline const Curve& logarithm_curve() {
    static const Curve curve = detail::curve_of([](double x) { return std::log2(1 + x); }, true, 126);
    return curve;
}

// The sine of `angle` * 2^-23 quarter turns, 0 to one quarter, in 28 bits behind the point. The step is that of the piece, so small sines have fewer digits than 22.
inline uint32_t quarter_sine(uint32_t angle) {
    if (angle == 0) return 0;
    if (angle == 1u << 23) return 1u << 28;
    const Curve& curve = sine_curve();
    const uint32_t down = (1u << 23) - angle;
    const uint32_t v = uint32_t(on(curve, down)) & ~3u;
    const int exponent = curve.piece[down >> 16].exponent;
    return exponent >= 122 ? v << (exponent - 122) : v >> (122 - exponent);
}
// An angle as a fixed point number: its place in the half turn it is in, and whether that is an odd one. The exponent moves the digits with its low five bits only, so an angle from 2^32 quarter turns on wraps in a way of its own.
inline bool half_turn(uint32_t b, uint32_t* angle, bool* odd) {
    const int exponent = int(b >> 23 & 255) - 127;
    if (exponent == 128) return false;
    uint32_t digits = (b & 0x7FFFFF) | 0x800000;
    if (exponent < -23) digits = 0;
    else if (exponent < 0) digits >>= -exponent;
    else if (exponent >= 32 && (exponent & 31) == 0) digits = 0;
    else digits <<= exponent & 31;
    *odd = (digits >> 24 & 1) != 0;
    *angle = digits & 0xFFFFFF;
    return true;
}
inline uint32_t sin_bits(uint32_t b) {
    uint32_t angle;
    bool odd;
    if (!half_turn(b, &angle, &odd)) return (b & kSign) | kNan;
    if (angle > 1u << 23) angle = (1u << 24) - angle;
    return bits(float(quarter_sine(angle)) * 0x1p-28f) | (((b >> 31) != 0) != odd ? kSign : 0);        // exact: 24 bits at most
}
inline uint32_t cos_bits(uint32_t b) {
    uint32_t angle;
    bool odd;
    if (!half_turn(b, &angle, &odd)) return kNan;
    const bool behind = angle >= 1u << 23;                                              // the second quarter begins at exactly one: cos(1) is -0
    if (behind) angle = (1u << 24) - angle;
    return bits(float(quarter_sine((1u << 23) - angle)) * 0x1p-28f) | (behind != odd ? kSign : 0);
}
inline uint32_t asin_bits(uint32_t b) {
    const uint32_t sign = b & kSign, m = b & kMagnitude;
    if (m > kOne) return sign | kNan;
    if (m == kOne) return sign | kOne;
    const int exponent = int(m >> 23) - 127;
    const uint32_t x = exponent < -23 ? 0 : ((m & 0x7FFFFF) | 0x800000) >> -exponent;
    if (x == 0) return sign;
    const Curve& curve = arcsine_curve();
    const uint32_t v = uint32_t(on(curve, x)) & (x >> 16 ? ~3u : ~1u);
    const int e = curve.piece[x >> 16].exponent;
    return sign | bits(float(e >= 120 ? v << (e - 120) : v >> (120 - e)) * 0x1p-30f);
}
// The exponent and the logarithm of the rest, cut off towards 0. The step is 2^-22 up to 4, then it doubles with each doubling of the exponent, and below 1 it is always 2^-15.
inline uint32_t log2_bits(uint32_t b) {
    if (is_small(b)) return kSign | kInfinity;
    if (b >> 31 || is_nan(b)) return kNan;
    if (b == kInfinity) return b;
    const int exponent = int(b >> 23) - 127;
    const int coarser = exponent < 0 ? 7 : exponent < 2 ? 0 : 31 - __builtin_clz(unsigned(exponent));
    const int64_t v = int64_t(exponent) * (1 << 24) + on(logarithm_curve(), b & 0x7FFFFF);
    const uint32_t m = uint32_t(v < 0 ? -v : v) & ~((4u << coarser) - 1);
    return bits(float(m) * 0x1p-24f) | (exponent < 0 ? kSign : 0);
}

// ---------------------------------------------------------------------------------------------------- instructions: one lane after the other, so the prefixes only reach the last one
template <class F> inline Result each(unsigned n, Lanes s, Prefix p, uint32_t ignored, F f) {
    s = last_source(s, n, p.s & ~ignored);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) d[i] = number(f(bits(s[i])));
    return finish(without(d, beyond(1, p.s) << (n - 1)), n, for_last_lane(p.d, n));
}
inline Result vrcp(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, 0, rcp_bits); }
inline Result vrsq(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, 0, rsq_bits); }
inline Result vsqrt(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, 0, sqrt_bits); }
inline Result vsin(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, 0, sin_bits); }
inline Result vcos(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, 0, cos_bits); }
inline Result vasin(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, 0, asin_bits); }
inline Result vexp2(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, 0, exp2_bits); }
inline Result vlog2(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, 0, log2_bits); }
// These three negate by themselves, and a prefix that negates as well has no say.
inline constexpr uint32_t kFirstNegative = 1u << 16;
inline Result vnrcp(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, kFirstNegative, [](uint32_t b) { return rcp_bits(b) ^ kSign; }); }
inline Result vnsin(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, kFirstNegative, [](uint32_t b) { return sin_bits(b) ^ kSign; }); }
inline Result vrexp2(unsigned n, Lanes s, Prefix p = {}) { return each(n, s, p, kFirstNegative, [](uint32_t b) { return exp2_bits(b ^ kSign); }); }

// ---------------------------------------------------------------------------------------------------- constants
// vcst: 0 and what is beyond the list are 0.
inline constexpr uint32_t kTable[20] = {
    0, 0x7F7FFFFF, 0x3FB504F3, 0x3F3504F3, 0x3F906EBB, 0x3F22F983, 0x3EA2F983, 0x3F490FDB, 0x3FC90FDB, 0x40490FDB,        // largest number, root 2, root 1/2, 2 / root pi, 2 / pi, 1 / pi, pi / 4, pi / 2, pi
    0x402DF854, 0x3FB8AA3B, 0x3EDE5BD9, 0x3F317218, 0x40135D8E, 0x40C90FDB, 0x3F060A92, 0x3E9A209B, 0x40549A78, 0x3F5DB3D7};   // e, log2 e, log10 e, ln 2, ln 10, 2 pi, pi / 6, log10 2, log2 10, root 3 / 2
inline Result vcst(unsigned n, unsigned which, Prefix p = {}) { return finish(same(number(which < 20 ? kTable[which] : 0)), n, p.d); }
// vzero, vone and vidt make their numbers from the constants of the s prefix, so what else is in it still counts.
inline Result vzero(unsigned n, Prefix p = {}) { return finish(source(same(0), n, rewritten(p.s, kAnyLane, constants_word(Constant::zero))), n, p.d); }
inline Result vone(unsigned n, Prefix p = {}) { return finish(source(same(0), n, rewritten(p.s, kAnyLane, constants_word(Constant::one))), n, p.d); }
// A column (or row) of the identity matrix: which one, the register number says.
constexpr uint32_t identity_word(unsigned one) { return constant_word(0, Constant(one == 0)) | constant_word(1, Constant(one == 1)) | constant_word(2, Constant(one == 2)) | constant_word(3, Constant(one == 3)); }
inline Result vidt(unsigned n, unsigned column, Prefix p = {}) { return finish(source(same(0), n, rewritten(p.s, kAnyLane, identity_word(column & (n - 1)))), n, p.d); }

// ---------------------------------------------------------------------------------------------------- a row of a rotation
// `places`: bits 0-1 the lane of the cosine, 2-3 that of the sine, bit 4 negates the sine. The other lanes are 0; when both have the same lane, the others are the sine. `over`: the lane of the result that is the very
// register of the angle, 4 when none is. The console writes the sine before it reads the angle for the cosine. The s prefix is for the sine, the d prefix leaves the cosine alone.
inline Result vrot(unsigned n, Lanes angle, unsigned places, unsigned over, Prefix p = {}) {
    const unsigned at_cosine = places & 3, at_sine = places >> 2 & 3;
    const Lanes a = source(angle, 1, p.s & ~kFirstNegative);
    const uint32_t sine = beyond(1, p.s) ? 0 : sin_bits(bits(a[0])) ^ (places & 16 ? kSign : 0);
    Lanes d = same(at_cosine == at_sine ? number(sine) : 0.0f);
    d[at_sine] = number(sine);
    const float again = over < 4 ? d[over] : angle[0];
    d[at_cosine] = number(cos_bits(bits(again)));
    return finish(d, n, p.d & ~(3u << 2 * at_cosine | 0x100u << at_cosine));
}

}  // namespace nue::legacy::mips::ops::vfpu
