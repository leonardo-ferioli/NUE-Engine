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

inline uint32_t spu_cut(uint32_t sign, unsigned __int128 m, int e) {    // to a single
    if (!m) return 0;
    const uint64_t high = uint64_t(m >> 64);
    const int top = high ? 127 - __builtin_clzll(high) : 63 - __builtin_clzll(uint64_t(m)), exponent = top + e + 127;
    if (exponent > 255) return sign | kSpuLargest;
    if (exponent < 1) return 0;
    const uint32_t fraction = uint32_t(top >= 23 ? m >> (top - 23) : m << (23 - top));
    return sign | uint32_t(exponent) << 23 | (fraction & 0x007FFFFFu);
}
inline uint32_t spu_plus(SPUNumber a, SPUNumber b) {                    // the sum of two numbers of up to 48 bits, cut once
    if (!a.m) return spu_cut(b.sign, b.m, b.e);
    if (!b.m) return spu_cut(a.sign, a.m, a.e);
    if (a.e < b.e) std::swap(a, b);
    const int apart = a.e - b.e;
    unsigned __int128 x = a.m, y = b.m;
    int e = b.e;
    if (apart > 64) x <<= 40, y = 1, e = a.e - 40;                      // b lies far below the last bit of a: it only counts that it is there
    else x <<= apart;
    if (a.sign == b.sign) return spu_cut(a.sign, x + y, e);
    return x >= y ? spu_cut(a.sign, x - y, e) : spu_cut(b.sign, y - x, e);
}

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
// Four words by a function of the words of the operands.
template <class F> inline SPURegister spu_each(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc, F one) {
    SPURegister r;
    for (int i = 0; i < 4; ++i) r.u32[i] = one(spu_number(ra.u32[i]), spu_number(rb.u32[i]), spu_number(rc.u32[i]));
    return r;
}
[[gnu::noinline]] inline SPURegister spu_fa(const SPURegister& ra, const SPURegister& rb) {
    return spu_each(ra, rb, rb, [](SPUNumber a, SPUNumber b, SPUNumber) { return spu_plus(a, b); });
}
[[gnu::noinline]] inline SPURegister spu_fs(const SPURegister& ra, const SPURegister& rb) {
    return spu_each(ra, rb, rb, [](SPUNumber a, SPUNumber b, SPUNumber) { return spu_plus(a, spu_minus(b)); });
}
[[gnu::noinline]] inline SPURegister spu_fm(const SPURegister& ra, const SPURegister& rb) {
    return spu_each(ra, rb, rb, [](SPUNumber a, SPUNumber b, SPUNumber) { const SPUNumber p = spu_times(a, b); return spu_cut(p.sign, p.m, p.e); });
}
// The product is not cut before the sum.
[[gnu::noinline]] inline SPURegister spu_fma(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {
    return spu_each(ra, rb, rc, [](SPUNumber a, SPUNumber b, SPUNumber c) { return spu_plus(spu_times(a, b), c); });
}
[[gnu::noinline]] inline SPURegister spu_fms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {             // a * b - c
    return spu_each(ra, rb, rc, [](SPUNumber a, SPUNumber b, SPUNumber c) { return spu_plus(spu_times(a, b), spu_minus(c)); });
}
[[gnu::noinline]] inline SPURegister spu_fnms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rc) {            // c - a * b
    return spu_each(ra, rb, rc, [](SPUNumber a, SPUNumber b, SPUNumber c) { return spu_plus(spu_minus(spu_times(a, b)), c); });
}

// ---- conversions. i8 is the field of the instruction: 155 - scale from an integer, 173 - scale to one.
[[gnu::noinline]] inline SPURegister spu_csflt(const SPURegister& ra, int32_t i8) {
    SPURegister r;
    for (int i = 0; i < 4; ++i) r.u32[i] = spu_cut(ra.u32[i] & kSpuSign, ra.s32[i] < 0 ? 0u - ra.u32[i] : ra.u32[i], (i8 & 0xFF) - 155);
    return r;
}
[[gnu::noinline]] inline SPURegister spu_cuflt(const SPURegister& ra, int32_t i8) {
    SPURegister r;
    for (int i = 0; i < 4; ++i) r.u32[i] = spu_cut(0, ra.u32[i], (i8 & 0xFF) - 155);
    return r;
}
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
