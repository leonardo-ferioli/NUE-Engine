// Double precision and FPSCR. Part of ops.h. By integers: right in any state of the host, and slow, which the console's was as well.
//
// The format is IEEE's, with infinities, NaNs and denormal results. Two things differ: an operand that is denormal counts as a zero of its sign, and a result that is not a number
// is always 0x7FF8000000000000. Each half of a register rounds by its own two bits of FPSCR, and leaves there what happened: these flags stay until the program writes them.
#pragma once
#include "nue_legacy/cell_spu/ops/lanes.h"

#include <initializer_list>
#include <utility>

namespace nue::legacy::cell_spu {

// The first word of FPSCR: bits 11-10 the rounding of the first double, 9-8 of the second. Flags of the first double are in the second word, those of the second one in the third.
enum SPURounding : uint32_t { kSpuNearest = 0, kSpuTowardZero = 1, kSpuUp = 2, kSpuDown = 3 };
enum SPUDoubleFlag : uint32_t {
    kSpuDenormal = 0x100,               // an operand was denormal
    kSpuNotANumber = 0x200,             // an operand was a NaN, and the result does not say which
    kSpuInvalid = 0x400, kSpuInexact = 0x800, kSpuUnderflow = 0x1000, kSpuOverflow = 0x2000,
};

inline SPURegister spu_fscrrd(const SPURegister& fpscr) { return fpscr; }
inline void spu_fscrwr(SPURegister& fpscr, const SPURegister& ra) { fpscr = spu_from(spu_u32(ra) & SPULanesU32{0xF07, 0x3F07, 0x3F07, 0xF07}); }
inline uint32_t spu_rounding(const SPURegister& fpscr, uint32_t half) { return fpscr.u32[3] >> (half ? 8 : 10) & 3; }           // half 0: the guest's first double
inline void spu_raise(SPURegister& fpscr, uint32_t half, uint32_t flags) { fpscr.u32[half ? 1 : 2] |= flags; }

namespace soft {                        // numbers taken apart
enum Kind : uint8_t { kZero, kNumber, kInfinity, kNaN };
struct Number { Kind kind; bool negative; unsigned __int128 m; int e; };                        // m * 2^e

inline constexpr uint64_t kSign = 0x8000000000000000ull, kInfinite = 0x7FF0000000000000ull, kDefaultNaN = 0x7FF8000000000000ull;

inline Number take(uint64_t bits, uint32_t& flags) {
    const bool negative = bits >> 63;
    const uint32_t exponent = uint32_t(bits >> 52) & 0x7FF;
    const uint64_t fraction = bits & 0x000FFFFFFFFFFFFFull;
    if (exponent == 0x7FF) {
        if (!fraction) return {kInfinity, negative, 0, 0};
        flags |= kSpuNotANumber;
        if (!(fraction >> 51)) flags |= kSpuInvalid;                    // a signalling one
        return {kNaN, false, 0, 0};
    }
    if (exponent) return {kNumber, negative, fraction | 1ull << 52, int(exponent) - 1075};
    if (fraction) flags |= kSpuDenormal;
    return {kZero, negative, 0, 0};
}
inline int top(unsigned __int128 m) {                                   // the number of the highest bit that is set
    const uint64_t high = uint64_t(m >> 64);
    return high ? 127 - __builtin_clzll(high) : 63 - __builtin_clzll(uint64_t(m));
}

// A format by its digits, the exponent of the last digit of its smallest numbers, and that of its largest.
struct Format { int digits, lowest, highest; };
inline constexpr Format kDouble = {53, -1074, 971}, kSingle = {24, -149, 104};

// The bits of m * 2^e, without a sign. m is not 0; its lowest bit may stand for everything below it.
inline uint64_t round(const Number& n, const Format& f, uint32_t rounding, uint32_t& flags) {
    const int highest_bit = top(n.m), need = highest_bit + 1 - f.digits;
    const int cut = f.lowest - n.e > need ? f.lowest - n.e : need;            // so many bits go. Denormal results have fewer digits
    const bool tiny = highest_bit + n.e < f.lowest + f.digits - 1;
    uint64_t kept;
    bool rest, half, above;                                             // is there something behind the last bit; is it half of it or more; is it more than half or less than half
    if (cut <= 0) kept = uint64_t(n.m << -cut), rest = half = above = false;
    else if (cut > 127) kept = 0, rest = above = true, half = false;    // far below the smallest number
    else {
        const unsigned __int128 one = 1, gone = n.m & ((one << cut) - 1), middle = one << (cut - 1);
        kept = uint64_t(n.m >> cut), rest = gone != 0, half = gone >= middle, above = gone != middle;
    }
    const bool up = rounding == kSpuNearest ? half && (above || (kept & 1)) : rest && (rounding == kSpuUp ? !n.negative : rounding == kSpuDown ? n.negative : false);
    kept += up;
    int e = n.e + cut;
    if (kept >> f.digits) kept >>= 1, ++e;                              // 1.11...1 became 10.00...0
    const uint64_t first = 1ull << (f.digits - 1);
    if (rest) flags |= kSpuInexact | (tiny ? kSpuUnderflow : 0);
    if (e > f.highest) {
        flags |= kSpuOverflow | kSpuInexact;
        const uint64_t infinite = uint64_t(f.highest - f.lowest + 2) * first;
        const bool stays = rounding == kSpuTowardZero || (rounding == kSpuUp && n.negative) || (rounding == kSpuDown && !n.negative);
        return infinite - stays;                                        // or the largest number, which comes right before it
    }
    return kept & first ? uint64_t(e - f.lowest + 1) * first | (kept & (first - 1)) : kept;
}
inline uint64_t give(const Number& n, uint32_t rounding, uint32_t& flags) {
    const uint64_t sign = n.negative ? kSign : 0;
    switch (n.kind) {
        case kZero: return sign;
        case kInfinity: return sign | kInfinite;
        case kNaN: return kDefaultNaN;
        case kNumber: break;
    }
    return sign | round(n, kDouble, rounding, flags);
}

inline Number times(const Number& a, const Number& b, uint32_t& flags) {
    const bool negative = a.negative != b.negative;
    if (a.kind == kNaN || b.kind == kNaN) return {kNaN, false, 0, 0};
    if (a.kind == kInfinity || b.kind == kInfinity) {
        if (a.kind != kZero && b.kind != kZero) return {kInfinity, negative, 0, 0};
        flags |= kSpuInvalid;                                           // infinity times 0, also when what is added to it is a NaN
        return {kNaN, false, 0, 0};
    }
    if (a.kind == kZero || b.kind == kZero) return {kZero, negative, 0, 0};
    return {kNumber, negative, a.m * b.m, a.e + b.e};
}
inline Number plus(Number a, Number b, uint32_t rounding, uint32_t& flags) {
    if (a.kind == kNaN || b.kind == kNaN) return {kNaN, false, 0, 0};
    if (a.kind == kInfinity || b.kind == kInfinity) {
        if (a.kind == b.kind && a.negative != b.negative) { flags |= kSpuInvalid; return {kNaN, false, 0, 0}; }
        return a.kind == kInfinity ? a : b;
    }
    if (a.kind == kZero && b.kind == kZero) return {kZero, a.negative == b.negative ? a.negative : rounding == kSpuDown, 0, 0};
    if (a.kind == kZero) return b;
    if (b.kind == kZero) return a;
    for (Number* n : {&a, &b}) {                                        // the first bit of both to the same place, with room above it for a carry and below it for the digits
        const int up = 124 - top(n->m);
        n->m <<= up, n->e -= up;
    }
    if (a.e < b.e) std::swap(a, b);
    // The lesser one moves down. What falls off its end stays as one bit at the end: enough to tell a half from more than a half, as some 70 bits lie between.
    const int down = a.e - b.e;
    if (down > 125) b.m = 1;
    else if (down) b.m = b.m >> down | (b.m << (128 - down) != 0);
    if (a.negative == b.negative) return {kNumber, a.negative, a.m + b.m, a.e};
    if (a.m == b.m) return {kZero, rounding == kSpuDown, 0, 0};
    return a.m > b.m ? Number{kNumber, a.negative, a.m - b.m, a.e} : Number{kNumber, b.negative, b.m - a.m, a.e};
}
}  // namespace soft

// Both halves by a function of the bits of the operands. u64[1] is the guest's first double.
template <class F> inline SPURegister spu_halves(SPURegister& fpscr, F one) {
    SPURegister r;
    for (uint32_t half = 0; half < 2; ++half) {
        uint32_t flags = 0;
        r.u64[1 - half] = one(1 - half, spu_rounding(fpscr, half), flags);
        spu_raise(fpscr, half, flags);
    }
    return r;
}
[[gnu::noinline]] inline SPURegister spu_dfa(const SPURegister& ra, const SPURegister& rb, SPURegister& fpscr) {
    return spu_halves(fpscr, [&](uint32_t lane, uint32_t rounding, uint32_t& flags) -> uint64_t {
        const soft::Number a = soft::take(ra.u64[lane], flags), b = soft::take(rb.u64[lane], flags);
        return soft::give(soft::plus(a, b, rounding, flags), rounding, flags);
    });
}
[[gnu::noinline]] inline SPURegister spu_dfs(const SPURegister& ra, const SPURegister& rb, SPURegister& fpscr) {
    return spu_halves(fpscr, [&](uint32_t lane, uint32_t rounding, uint32_t& flags) -> uint64_t {
        const soft::Number a = soft::take(ra.u64[lane], flags);
        soft::Number b = soft::take(rb.u64[lane], flags);
        b.negative = !b.negative;
        return soft::give(soft::plus(a, b, rounding, flags), rounding, flags);
    });
}
[[gnu::noinline]] inline SPURegister spu_dfm(const SPURegister& ra, const SPURegister& rb, SPURegister& fpscr) {
    return spu_halves(fpscr, [&](uint32_t lane, uint32_t rounding, uint32_t& flags) -> uint64_t {
        const soft::Number a = soft::take(ra.u64[lane], flags), b = soft::take(rb.u64[lane], flags);
        return soft::give(soft::times(a, b, flags), rounding, flags);
    });
}
// a * b + t or a * b - t, rounded once. The negative ones turn the sign of the rounded result, unless it is not a number.
template <bool Minus, bool Turn> [[gnu::noinline]] inline SPURegister spu_double_fused(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt, SPURegister& fpscr) {
    return spu_halves(fpscr, [&](uint32_t lane, uint32_t rounding, uint32_t& flags) -> uint64_t {
        const soft::Number a = soft::take(ra.u64[lane], flags), b = soft::take(rb.u64[lane], flags);
        soft::Number t = soft::take(rt.u64[lane], flags);
        t.negative = t.negative != Minus;
        const uint64_t r = soft::give(soft::plus(soft::times(a, b, flags), t, rounding, flags), rounding, flags);
        return Turn && r != soft::kDefaultNaN ? r ^ soft::kSign : r;
    });
}
inline SPURegister spu_dfma(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt, SPURegister& fpscr) { return spu_double_fused<false, false>(ra, rb, rt, fpscr); }
inline SPURegister spu_dfms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt, SPURegister& fpscr) { return spu_double_fused<true, false>(ra, rb, rt, fpscr); }
inline SPURegister spu_dfnms(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt, SPURegister& fpscr) { return spu_double_fused<true, true>(ra, rb, rt, fpscr); }
inline SPURegister spu_dfnma(const SPURegister& ra, const SPURegister& rb, const SPURegister& rt, SPURegister& fpscr) { return spu_double_fused<false, true>(ra, rb, rt, fpscr); }

// ---- between the two formats. Here a single is IEEE's, with infinities and NaNs: words 0 and 2 on the side of the singles.
inline SPURegister spu_fesd(const SPURegister& ra, SPURegister& fpscr) {
    return spu_halves(fpscr, [&](uint32_t lane, uint32_t, uint32_t& flags) -> uint64_t {
        const uint32_t a = ra.u32[lane * 2 + 1], exponent = a >> 23 & 0xFF;
        const uint64_t sign = uint64_t(a & 0x80000000u) << 32, fraction = uint64_t(a & 0x007FFFFFu) << 29;
        if (exponent == 255) {
            if (!fraction) return sign | soft::kInfinite;
            flags |= kSpuNotANumber | (a & 0x00400000u ? 0 : kSpuInvalid);
            return soft::kDefaultNaN;
        }
        if (!exponent && fraction) flags |= kSpuDenormal;
        return exponent ? sign | uint64_t(exponent + 896) << 52 | fraction : sign;
    });
}
[[gnu::noinline]] inline SPURegister spu_frds(const SPURegister& ra, SPURegister& fpscr) {
    return spu_halves(fpscr, [&](uint32_t lane, uint32_t rounding, uint32_t& flags) -> uint64_t {
        const soft::Number a = soft::take(ra.u64[lane], flags);
        const uint64_t sign = a.negative ? soft::kSign : 0;
        switch (a.kind) {
            case soft::kZero: return sign;
            case soft::kInfinity: return sign | 0x7F80000000000000ull;
            case soft::kNaN: return 0x7FC0000000000000ull;
            case soft::kNumber: break;
        }
        return sign | soft::round(a, soft::kSingle, rounding, flags) << 32;
    });
}

}  // namespace nue::legacy::cell_spu
