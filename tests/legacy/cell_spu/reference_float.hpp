// The floating-point half of reference.hpp, which includes it.
#pragma once
#include "reference.hpp"

namespace nue::legacy::cell_spu::reference {

// ---- a whole number without a sign, of so many words of 64 bits; bit 0 is worth 2^Lowest
template <int Words, int Lowest> struct Wide {
    u64 w[Words] = {};

    void add_bit(int n) {                                               // n counts from bit 0
        int k = n / 64;
        for (u64 carry = 1ull << (n % 64); carry && k < Words; ++k) { w[k] += carry; carry = w[k] < carry; }
    }
    // m * 2^e. Every bit has its place by itself.
    static Wide of(u64 m, int e) { Wide r; for (int n = 0; n < 64; ++n) if (m >> n & 1) r.add_bit(e - Lowest + n); return r; }
    Wide times(u64 m, int e) const {                                    // this * m * 2^e: the sum of what each bit of m gives. e may be negative
        Wide r;
        for (int n = 0; n < 64 * Words; ++n) {
            if (!w[n / 64]) { n |= 63; continue; }
            if (bit(n)) for (int k = 0; k < 64; ++k) if (m >> k & 1) r.add_bit(n + k + e);
        }
        return r;
    }
    bool bit(int n) const { return n >= 0 && n < 64 * Words && (w[n / 64] >> (n % 64) & 1); }
    int top() const { for (int n = Words; n--;) if (w[n]) return n * 64 + 63 - __builtin_clzll(w[n]); return -1; }
    bool any_below(int n) const {
        for (int k = 0; k < n && k < 64 * Words; ++k) {
            if (!w[k / 64]) k |= 63;
            else if (bit(k)) return true;
        }
        return false;
    }
    int compare(const Wide& o) const { for (int n = Words; n--;) if (w[n] != o.w[n]) return w[n] < o.w[n] ? -1 : 1; return 0; }
    Wide plus(const Wide& o) const {
        Wide r;
        u64 carry = 0;
        for (int n = 0; n < Words; ++n) { const u64 s = w[n] + o.w[n], t = s + carry; carry = u64(s < w[n]) | u64(t < s); r.w[n] = t; }
        return r;
    }
    Wide minus(const Wide& o) const {                                   // o is not larger
        Wide r;
        u64 borrow = 0;
        for (int n = 0; n < Words; ++n) { const u64 s = w[n] - o.w[n], t = s - borrow; borrow = u64(w[n] < o.w[n]) | u64(s < borrow); r.w[n] = t; }
        return r;
    }
};
template <class W> struct Signed { bool negative; W size; };
template <class W> Signed<W> sum(const Signed<W>& a, const Signed<W>& b) {
    if (a.negative == b.negative) return {a.negative, a.size.plus(b.size)};
    const int order = a.size.compare(b.size);
    if (order == 0) return {false, {}};
    return order > 0 ? Signed<W>{a.negative, a.size.minus(b.size)} : Signed<W>{b.negative, b.size.minus(a.size)};
}

// ---- single precision: an exponent of 0 is the number 0, one of 255 is like the others; cut off; the largest number for all above it, +0 for all below 2^-126
using Single = Wide<10, -300>;                                          // two exponents of -126 with 23 digits behind them, up to 2^258
inline Signed<Single> single(u32 x) {
    const int exponent = int(x >> 23 & 0xFF);
    return {x >> 31 != 0, exponent ? Single::of((x & 0x7FFFFF) | 0x800000, exponent - 150) : Single{}};
}
inline Signed<Single> product(u32 x, u32 y) {
    const Signed<Single> a = single(x);
    const int exponent = int(y >> 23 & 0xFF);
    return {(x ^ y) >> 31 != 0, exponent ? a.size.times((y & 0x7FFFFF) | 0x800000, exponent - 150) : Single{}};
}
inline Signed<Single> negative(Signed<Single> a) { a.negative = !a.negative; return a; }
inline u32 cut(const Signed<Single>& a) {
    const int top = a.size.top(), exponent = top - 300 + 127;
    if (top < 0 || exponent < 1) return 0;
    const u32 sign = a.negative ? 0x80000000u : 0;
    if (exponent > 255) return sign | 0x7FFFFFFF;
    u32 fraction = 0;
    for (int n = 1; n <= 23; ++n) fraction = fraction << 1 | u32(a.size.bit(top - n));
    return sign | u32(exponent) << 23 | fraction;
}
inline Quad fa(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 y) { return cut(sum(single(x), single(y))); }); }
inline Quad fs(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 y) { return cut(sum(single(x), negative(single(y)))); }); }
inline Quad fm(const Quad& a, const Quad& b) { return with<u32>(a, b, [](u32 x, u32 y) { return cut(product(x, y)); }); }
inline Quad fma(const Quad& a, const Quad& b, const Quad& c) { return with<u32>(a, b, c, [](u32 x, u32 y, u32 z) { return cut(sum(product(x, y), single(z))); }); }
inline Quad fms(const Quad& a, const Quad& b, const Quad& c) { return with<u32>(a, b, c, [](u32 x, u32 y, u32 z) { return cut(sum(product(x, y), negative(single(z)))); }); }
inline Quad fnms(const Quad& a, const Quad& b, const Quad& c) { return with<u32>(a, b, c, [](u32 x, u32 y, u32 z) { return cut(sum(single(z), negative(product(x, y)))); }); }

// The sign of a - b, and of |a| - |b|: -1, 0, 1
inline int order(u32 x, u32 y) {
    const Signed<Single> d = sum(single(x), negative(single(y)));
    return d.size.top() < 0 ? 0 : d.negative ? -1 : 1;
}
inline int order_of_sizes(u32 x, u32 y) { return order(x & 0x7FFFFFFF, y & 0x7FFFFFFF); }
inline Quad fceq(const Quad& a, const Quad& b) { return where<u32>(a, b, [](u32 x, u32 y) { return order(x, y) == 0; }); }
inline Quad fcgt(const Quad& a, const Quad& b) { return where<u32>(a, b, [](u32 x, u32 y) { return order(x, y) > 0; }); }
inline Quad fcmeq(const Quad& a, const Quad& b) { return where<u32>(a, b, [](u32 x, u32 y) { return order_of_sizes(x, y) == 0; }); }
inline Quad fcmgt(const Quad& a, const Quad& b) { return where<u32>(a, b, [](u32 x, u32 y) { return order_of_sizes(x, y) > 0; }); }

// ---- between integers and singles
inline Quad csflt(const Quad& a, s32 i8) {
    return with<u32>(a, [&](u32 x) { const s64 v = s32(x); return cut({v < 0, Single::of(u64(v < 0 ? -v : v), i8 - 155)}); });
}
inline Quad cuflt(const Quad& a, s32 i8) { return with<u32>(a, [&](u32 x) { return cut({false, Single::of(x, i8 - 155)}); }); }
// The number times 2^(173 - i8) without what is behind the point; `limit` and more when it does not fit. Of the exponent's part, which decides for a zero too, see float_exact.h.
inline u64 whole(u32 x, s32 i8, u64 limit) {
    const int up = int(x >> 23 & 0xFF) - 150 + 173 - i8;
    if (up + 24 > 63) return limit;
    if (!(x >> 23 & 0xFF)) return up + 24 >= (limit == 1ull << 31 ? 32 : 33) ? limit : 0;
    u64 v = (x & 0x7FFFFF) | 0x800000;
    for (int n = 0; n < up; ++n) v *= 2;
    for (int n = 0; n > up; --n) v /= 2;
    return v < limit ? v : limit;
}
inline Quad cflts(const Quad& a, s32 i8) {
    return with<u32>(a, [&](u32 x) -> u32 { const u64 v = whole(x, i8, 1ull << 31); return x >> 31 ? 0u - u32(v) : v == 1ull << 31 ? 0x7FFFFFFF : u32(v); });
}
inline Quad cfltu(const Quad& a, s32 i8) {
    return with<u32>(a, [&](u32 x) -> u32 { const u64 v = whole(x, i8, 1ull << 32); return x >> 31 ? 0 : v == 1ull << 32 ? 0xFFFFFFFF : u32(v); });
}

// ---- estimates. The tables are those of ops/estimate.h, whose numbers the tests look at by themselves; here is what is done with them.
inline Quad frest(const Quad& a) {
    return with<u32>(a, [](u32 x) {
        const int exponent = int(x >> 23 & 0xFF), turned = exponent == 0 ? 255 : 253 - exponent;
        return (x & 0x80000000u) | u32(turned < 0 ? 0 : turned) << 23 | kSpuReciprocal[x >> 18 & 31];
    });
}
inline Quad frsqest(const Quad& a) {
    return with<u32>(a, [](u32 x) { const u32 exponent = x >> 23 & 0xFF; return (exponent ? 190 - (exponent + 1) / 2 : 255) << 23 | kSpuReciprocalRoot[x >> 18 & 63]; });
}
// (1.point - 0.000step * 0.y) * 2^exponent: 13 digits of a point, 10 of a step that begin behind three more, 19 of y
inline Quad fi(const Quad& a, const Quad& b) {
    return with<u32>(a, b, [](u32 x, u32 estimate) {
        const int exponent = int(estimate >> 23 & 0xFF);
        if (!exponent) return 0u;
        const u64 point = 0x2000 | (estimate >> 10 & 0x1FFF), step = estimate & 0x3FF, y = x & 0x7FFFF;
        return cut({estimate >> 31 != 0, Single::of((point << 19) - step * y, exponent - 127 - 32)});
    });
}

// ---- double precision
using Double = Wide<67, -2148>;                                         // two exponents of -1022 with 52 digits behind them, up to 2^2048 * 2^2 of a sum
enum { kNearest = 0, kZero = 1, kUp = 2, kDown = 3 };
struct Rounding { int mode; u32& flags; };                              // flags as they stand in FPSCR
constexpr u64 kInf = 0x7FF0000000000000ull, kNan = 0x7FF8000000000000ull, kTop = 1ull << 63;
inline bool is_nan(u64 x) { return (x & ~kTop) > kInf; }
inline bool is_inf(u64 x) { return (x & ~kTop) == kInf; }
inline u64 operand(u64 x, u32& flags) {                                 // a denormal one is a zero of its sign
    if (is_nan(x)) flags |= x & 1ull << 51 ? 0x200 : 0x600;
    if (!(x & kInf) && (x & ~kTop)) { flags |= 0x100; return x & kTop; }
    return x;
}
// A number that is not 0 into a format: digits, the exponent of the smallest ordinary number, bits of the exponent
inline u64 round(const Signed<Double>& a, Rounding r, int digits, int smallest, int exponent_bits) {
    const int top = a.size.top(), exponent = top - 2148, bias = (1 << (exponent_bits - 1)) - 1;
    const int last = (exponent < smallest ? smallest + 2148 : top) - (digits - 1);                  // the place of the last digit
    u64 kept = 0;
    for (int n = top > last ? top : last; n >= last; --n) kept = kept << 1 | u64(a.size.bit(n));
    const bool half = a.size.bit(last - 1), less = a.size.any_below(last - 1), inexact = half || less;
    if (r.mode == kNearest ? half && (less || (kept & 1)) : inexact && ((r.mode == kUp && !a.negative) || (r.mode == kDown && a.negative))) ++kept;
    if (inexact) r.flags |= 0x800 | (exponent < smallest ? 0x1000 : 0);
    // The bits of a format are in the order of its numbers: one more than the last fraction is the next exponent.
    const u64 field = u64((exponent < smallest ? smallest : exponent) + bias - 1), infinite = u64((1 << exponent_bits) - 1) << (digits - 1);
    u64 bits = (field << (digits - 1)) + kept;                          // `kept` brings its first digit, which counts as one exponent
    if (bits >= infinite) {
        r.flags |= 0x2800;
        const bool stays = r.mode == kZero || (r.mode == kUp && a.negative) || (r.mode == kDown && !a.negative);
        bits = stays ? infinite - 1 : infinite;
    }
    return bits;
}
inline u64 sign_of_zero(bool a, bool b, int mode) { return (a == b ? a : mode == kDown) ? kTop : 0; }
inline Signed<Double> number(u64 x) {
    const int exponent = int(x >> 52 & 0x7FF);
    return {x >> 63 != 0, exponent ? Double::of((x & 0xFFFFFFFFFFFFFull) | 1ull << 52, exponent - 1075) : Double{}};
}
// x * y + z, or x * y alone, rounded once
inline u64 fused(u64 x, u64 y, const u64* z, Rounding r) {
    x = operand(x, r.flags), y = operand(y, r.flags);
    const u64 c = z ? operand(*z, r.flags) : 0;
    if (is_nan(x) || is_nan(y)) return kNan;
    const bool negative = (x ^ y) >> 63, endless = is_inf(x) || is_inf(y);
    if (endless && (!(x & ~kTop) || !(y & ~kTop))) { r.flags |= 0x400; return kNan; }
    if (is_nan(c)) return kNan;
    if (endless) {
        if (z && is_inf(c) && (c >> 63 != 0) != negative) { r.flags |= 0x400; return kNan; }
        return (negative ? kTop : 0) | kInf;
    }
    if (is_inf(c)) return c;
    const int exponent = int(y >> 52 & 0x7FF);
    Signed<Double> p = {negative, exponent ? number(x).size.times((y & 0xFFFFFFFFFFFFFull) | 1ull << 52, exponent - 1075) : Double{}};
    if (z) {
        const Signed<Double> s = sum(p, number(c));
        if (s.size.top() < 0) return p.size.top() < 0 ? sign_of_zero(negative, c >> 63, r.mode) : r.mode == kDown ? kTop : 0;
        p = s;
    } else if (p.size.top() < 0) {
        return negative ? kTop : 0;
    }
    return (p.negative ? kTop : 0) | round(p, r, 53, -1022, 11);
}
inline u64 turned(u64 x) { return is_nan(x) ? x : x ^ kTop; }
inline u64 added(u64 x, u64 y, Rounding r) {                            // x * 1 + y, for which x must not be a NaN: 1 changes nothing else
    return fused(x, 0x3FF0000000000000ull, &y, r);
}
// Both halves, each with its own rounding and its own flags
template <class F> Quad doubles(Quad& fpscr, F f) {
    const u32 w = get<u32>(fpscr, 0);
    return each<u64>([&](int n) {
        u32 flags = 0;
        const u64 r = f(n, Rounding{int(w >> (n ? 8 : 10) & 3), flags});
        set<u32>(fpscr, 1 + n, get<u32>(fpscr, 1 + n) | flags);
        return r;
    });
}
inline Quad dfa(const Quad& a, const Quad& b, Quad& f) { return doubles(f, [&](int n, Rounding r) { return added(get<u64>(a, n), get<u64>(b, n), r); }); }
inline Quad dfs(const Quad& a, const Quad& b, Quad& f) { return doubles(f, [&](int n, Rounding r) { return added(get<u64>(a, n), turned(get<u64>(b, n)), r); }); }
inline Quad dfm(const Quad& a, const Quad& b, Quad& f) { return doubles(f, [&](int n, Rounding r) { return fused(get<u64>(a, n), get<u64>(b, n), nullptr, r); }); }
template <bool Minus, bool Turn> Quad fused(const Quad& a, const Quad& b, const Quad& t, Quad& f) {
    return doubles(f, [&](int n, Rounding r) {
        const u64 c = Minus ? turned(get<u64>(t, n)) : get<u64>(t, n), v = fused(get<u64>(a, n), get<u64>(b, n), &c, r);
        return Turn ? turned(v) : v;
    });
}
inline Quad dfma(const Quad& a, const Quad& b, const Quad& t, Quad& f) { return fused<false, false>(a, b, t, f); }
inline Quad dfms(const Quad& a, const Quad& b, const Quad& t, Quad& f) { return fused<true, false>(a, b, t, f); }
inline Quad dfnms(const Quad& a, const Quad& b, const Quad& t, Quad& f) { return fused<true, true>(a, b, t, f); }
inline Quad dfnma(const Quad& a, const Quad& b, const Quad& t, Quad& f) { return fused<false, true>(a, b, t, f); }
inline Quad fesd(const Quad& a, Quad& f) {                              // words 0 and 2, singles as IEEE has them
    return doubles(f, [&](int n, Rounding r) -> u64 {
        const u32 x = get<u32>(a, 2 * n), size = x & 0x7FFFFFFF;
        const u64 sign = x >> 31 ? kTop : 0;
        if (size > 0x7F800000) { r.flags |= x & 0x400000 ? 0x200 : 0x600; return kNan; }
        if (size == 0x7F800000) return sign | kInf;
        if (size < 0x00800000) { if (size) r.flags |= 0x100; return sign; }
        return sign | (u64(size) << 29) + (896ull << 52);
    });
}
inline Quad frds(const Quad& a, Quad& f) {
    return doubles(f, [&](int n, Rounding r) -> u64 {
        const u64 x = operand(get<u64>(a, n), r.flags), sign = x & kTop;
        if (is_nan(x)) return 0x7FC00000ull << 32;
        if (is_inf(x)) return sign | 0x7F800000ull << 32;
        return x == sign ? sign : sign | round(number(x), r, 24, -126, 8) << 32;
    });
}
inline Quad fscrrd(const Quad& f) { return f; }
inline void fscrwr(Quad& f, const Quad& a) { for (int n = 0; n < 4; ++n) set<u32>(f, n, get<u32>(a, n) & (n == 0 || n == 3 ? 0x00000F07u : 0x00003F07u)); }

}  // namespace nue::legacy::cell_spu::reference
