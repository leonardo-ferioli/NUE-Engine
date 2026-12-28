// Single precision by integers: the same result in any state of the host. Part of ops.h; its namespace is `exact`.
//
// A single of the SPU is not IEEE. An exponent of 255 is an exponent like any other: there is no infinity and no NaN, and the largest number is 0x7FFFFFFF, nearly 2^129. An
// exponent of 0 is the number 0, whatever the fraction. Results are cut off. One that is too large becomes the largest number, one below 2^-126 becomes +0; a zero is always +0.
//
// The fast forms (float.h) come here for the lanes they cannot do. A port that defines SPU_EXACT_FLOAT before it includes ops.h gets these for everything.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

#include <utility>

namespace nue::legacy::cell_spu {

inline constexpr uint32_t kSpuSign = 0x80000000u, kSpuLargest = 0x7FFFFFFFu;

// sign, m * 2^e. m is 0 for the number 0.
struct SPUNumber { uint32_t sign; uint64_t m; int e; };
inline SPUNumber spu_number(uint32_t x) {
    const uint32_t exponent = x >> 23 & 0xFF;
    return {x & kSpuSign, exponent ? (x & 0x007FFFFFu) | 0x00800000u : 0, int(exponent) - 150};
}
inline SPUNumber spu_minus(SPUNumber n) { n.sign ^= kSpuSign; return n; }
inline SPUNumber spu_times(SPUNumber a, SPUNumber b) { return {a.sign ^ b.sign, a.m * b.m, a.e + b.e}; }                           // whole: 48 bits

// The same with room for a sum: what an instruction computes, before it is cut to a single.
struct SPUWide { uint32_t sign; unsigned __int128 m; int e; };
inline int spu_top(unsigned __int128 m) {                               // the number of the highest bit that is set; m is not 0
    const uint64_t high = uint64_t(m >> 64);
    return high ? 127 - __builtin_clzll(high) : 63 - __builtin_clzll(uint64_t(m));
}
inline uint32_t spu_cut(const SPUWide& n) {
    if (!n.m) return 0;
    const int top = spu_top(n.m), exponent = top + n.e + 127;
    if (exponent > 255) return n.sign | kSpuLargest;
    if (exponent < 1) return 0;
    const uint32_t fraction = uint32_t(top >= 23 ? n.m >> (top - 23) : n.m << (23 - top));
    return n.sign | uint32_t(exponent) << 23 | (fraction & 0x007FFFFFu);
}
inline SPUWide spu_sum(SPUNumber a, SPUNumber b) {                      // of two numbers of up to 48 bits
    if (!a.m) return {b.sign, b.m, b.e};
    if (!b.m) return {a.sign, a.m, a.e};
    if (a.e < b.e) std::swap(a, b);
    const int apart = a.e - b.e;
    unsigned __int128 x = a.m, y = b.m;
    int e = b.e;
    if (apart > 64) x <<= 40, y = 1, e = a.e - 40;                      // b lies far below the last bit of a: it only counts that it is there
    else x <<= apart;
    if (a.sign == b.sign) return {a.sign, x + y, e};
    return x >= y ? SPUWide{a.sign, x - y, e} : SPUWide{b.sign, y - x, e};
}

// What each instruction computes, from one word of each operand. The conversions have i8, the field of the instruction, in the place of b: 155 - scale.
namespace whole {
inline SPUWide fa(uint32_t a, uint32_t b, uint32_t) { return spu_sum(spu_number(a), spu_number(b)); }
inline SPUWide fs(uint32_t a, uint32_t b, uint32_t) { return spu_sum(spu_number(a), spu_minus(spu_number(b))); }
inline SPUWide fm(uint32_t a, uint32_t b, uint32_t) { const SPUNumber p = spu_times(spu_number(a), spu_number(b)); return {p.sign, p.m, p.e}; }
// The product is not cut before the sum.
inline SPUWide fma(uint32_t a, uint32_t b, uint32_t c) { return spu_sum(spu_times(spu_number(a), spu_number(b)), spu_number(c)); }
inline SPUWide fms(uint32_t a, uint32_t b, uint32_t c) { return spu_sum(spu_times(spu_number(a), spu_number(b)), spu_minus(spu_number(c))); }        // a * b - c
inline SPUWide fnms(uint32_t a, uint32_t b, uint32_t c) { return spu_sum(spu_minus(spu_times(spu_number(a), spu_number(b))), spu_number(c)); }       // c - a * b
inline SPUWide csflt(uint32_t a, uint32_t i8, uint32_t) { return {a & kSpuSign, a & kSpuSign ? 0u - a : a, int(i8 & 0xFF) - 155}; }
inline SPUWide cuflt(uint32_t a, uint32_t i8, uint32_t) { return {0, a, int(i8 & 0xFF) - 155}; }
}  // namespace whole
using SPUWhole = SPUWide(uint32_t, uint32_t, uint32_t);

// What a comparison sees: the number as an integer that is in the same order, and 0 for every zero.
inline SPULanesS32 spu_magnitude(const SPURegister& r) {
    const SPULanesS32 m = (SPULanesS32)(spu_u32(r) & kSpuLargest);
    return m & (m > 0x007FFFFF);
}
inline SPULanesS32 spu_order(const SPURegister& r) {
    const SPULanesS32 m = spu_magnitude(r), sign = spu_s32(r) >> 31;
    return (m ^ sign) - sign;
}
inline SPURegister spu_fceq(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_order(ra) == spu_order(rb)); }
inline SPURegister spu_fcgt(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_order(ra) > spu_order(rb)); }
inline SPURegister spu_fcmeq(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_magnitude(ra) == spu_magnitude(rb)); }
inline SPURegister spu_fcmgt(const SPURegister& ra, const SPURegister& rb) { return spu_from(spu_magnitude(ra) > spu_magnitude(rb)); }

namespace exact {
// Four words, each by itself.
template <SPUWhole* Whole> inline SPURegister spu_each(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    SPURegister r;
    for (int i = 0; i < 4; ++i) r.u32[i] = spu_cut(Whole(ra.u32[i], rb.u32[i], rc.u32[i]));
    return r;
}
[[gnu::noinline]] inline SPURegister spu_fa(const SPURegister& ra, const SPURegister& rb) { return spu_each<whole::fa>(ra, rb, rb); }
[[gnu::noinline]] inline SPURegister spu_fs(const SPURegister& ra, const SPURegister& rb) { return spu_each<whole::fs>(ra, rb, rb); }
[[gnu::noinline]] inline SPURegister spu_fm(const SPURegister& ra, const SPURegister& rb) { return spu_each<whole::fm>(ra, rb, rb); }
[[gnu::noinline]] inline SPURegister spu_fma(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) { return spu_each<whole::fma>(ra, rb, rc); }
[[gnu::noinline]] inline SPURegister spu_fms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) { return spu_each<whole::fms>(ra, rb, rc); }
[[gnu::noinline]] inline SPURegister spu_fnms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) { return spu_each<whole::fnms>(ra, rb, rc); }

// ---- conversions. i8 is the field of the instruction: 155 - scale from an integer, 173 - scale to one.
[[gnu::noinline]] inline SPURegister spu_csflt(const SPURegister& ra, int32_t i8) { return spu_each<whole::csflt>(ra, spu_from(spu_all32(uint32_t(i8))), ra); }
[[gnu::noinline]] inline SPURegister spu_cuflt(const SPURegister& ra, int32_t i8) { return spu_each<whole::cuflt>(ra, spu_from(spu_all32(uint32_t(i8))), ra); }
// Cut off, and the nearest integer for what does not fit. The console decides that from the exponent alone, so with a scale above 157 even 0 "does not fit": measured on a console
// by ps3recomp (third_party/ps3recomp in src/legacy/cell_spu), as is that a negative number becomes 0 without a sign whatever its size.
[[gnu::noinline]] inline SPURegister spu_cflts(const SPURegister& ra, int32_t i8) {
    SPURegister r;
    for (int i = 0; i < 4; ++i) {
        const SPUNumber n = spu_number(ra.u32[i]);
        const int up = n.e + 173 - (i8 & 0xFF);
        const uint32_t m = up >= 0 ? uint32_t(n.m) << (up & 31) : up > -24 ? uint32_t(n.m) >> -up : 0;
        r.u32[i] = up >= 8 ? kSpuLargest + (n.sign >> 31) : n.sign ? 0u - m : m;
    }
    return r;
}
[[gnu::noinline]] inline SPURegister spu_cfltu(const SPURegister& ra, int32_t i8) {
    SPURegister r;
    for (int i = 0; i < 4; ++i) {
        const SPUNumber n = spu_number(ra.u32[i]);
        const int up = n.e + 173 - (i8 & 0xFF);
        const uint32_t m = up >= 0 ? uint32_t(n.m) << (up & 31) : up > -24 ? uint32_t(n.m) >> -up : 0;
        r.u32[i] = n.sign ? 0 : up >= 9 ? 0xFFFFFFFFu : m;
    }
    return r;
}
}  // namespace exact

// With i8 of 14 and less, a scale that no assembler writes, the console leaves the rule for numbers whose exponent is large enough, and the result is made of something that is
// not in the operand. Nobody knows the rule; the functions give the nearest integer there, and whoever runs such an instruction can ask first.
inline bool spu_conversion_unknown(const SPURegister& ra, int32_t i8, bool to_unsigned) {
    if ((i8 & 0xFF) > 14) return false;
    for (int i = 0; i < 4; ++i) {
        const int up = int(ra.u32[i] >> 23 & 0xFF) + 23 - (i8 & 0xFF);
        if (up >= 264 && !(to_unsigned && (ra.s32[i] < 0 || up == 264))) return true;
    }
    return false;
}

}  // namespace nue::legacy::cell_spu
