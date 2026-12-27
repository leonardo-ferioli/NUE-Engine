// Sums, products, quotients, dot products, the smaller and the larger, and the instructions of the vector unit that are made of them.
//
// How the unit calculates (PPSSPP, Core/MIPS/MIPSVFPUUtils.cpp, which describes what was measured on consoles; GPL-2.0-or-later, 29f0a23d, nothing copied):
//   - it rounds to the nearest number, to the even one from the middle, whatever mode coprocessor 1 is in (class Nearest);
//   - there are no numbers below the smallest normal one: an operand like that counts as 0, a result becomes 0, each with its sign;
//   - a NaN that it makes is 0x7F800001. The product and the quotient give it the sign that a number would have, a sum the sign of the first operand that is a NaN;
//   - a dot product is not a chain of sums: see dot().
// The bits of a NaN after vadd and vsub are not known for certain; everything else here is as described there.
#pragma once

#include "nue_legacy/mips/ops/vfpu_prefix.hpp"
#include "nue_legacy/mips/rounding.hpp"

namespace nue::legacy::mips::ops::vfpu {

// While one of these lives, this thread rounds to the nearest. The recompiler puts it around the instructions of a function that sets a mode itself (ctc1); others are called in the usual mode, as every compiler's code is.
class Nearest {
public:
    explicit Nearest(const AllegrexContext& ctx) : mode_(ctx.fcr31 & kFcr31Rounding) { if (mode_) set_float_modes(0); }
    ~Nearest() { if (mode_) set_float_modes(mode_); }
    Nearest(const Nearest&) = delete;
    Nearest& operator=(const Nearest&) = delete;
private:
    uint32_t mode_;
};

// ---------------------------------------------------------------------------------------------------- four lanes at a time
// Numbers below the smallest normal one become 0.
inline Lanes flushed(Lanes v) {
    const Words w = (Words)v;
    const Words normal = (Words)((w & splat(kInfinity)) != splat(0));
    return (Lanes)(w & (normal | splat(kSign)));
}
inline Words nans(Words w) { return (Words)((Whole)(w & splat(kMagnitude)) > (Whole)splat(kInfinity)); }
inline Lanes settled(Lanes r, Words nan) {
    const Words w = (Words)flushed(r);
    return (Lanes)choose(nans(w), nan, w);
}

inline Words nan_of_sum(Lanes a, Lanes b) {
    const Words x = (Words)a, y = (Words)b, first = nans(x), second = nans(y);
    return (((x & first) | (y & ~first & second)) & splat(kSign)) | splat(kNan);
}
inline Lanes sum(Lanes a, Lanes b) {
    a = flushed(a);
    b = flushed(b);
    return settled(a + b, nan_of_sum(a, b));
}
inline Lanes difference(Lanes a, Lanes b) {
    a = flushed(a);
    b = flushed(b);
    return settled(a - b, nan_of_sum(a, b));
}

// A product or quotient that the host rounded up to the smallest normal number is 0 for the unit when it was too small before: `exact` is the same worked out with more digits than can matter.
inline float edge(float r, double exact) {
    constexpr double limit = 0x1.FFFFFFp-127;                                          // from here on it rounds up to 2^-126 with 24 bits and any exponent
    return (bits(r) & kMagnitude) == 0x00800000u && exact < limit && exact > -limit ? number(bits(r) & kSign) : r;
}
inline Words at_the_edge(Lanes r) { return (Words)(((Words)r & splat(kMagnitude)) == splat(0x00800000u)); }
inline Words nan_of_product(Lanes a, Lanes b) { return (((Words)a ^ (Words)b) & splat(kSign)) | splat(kNan); }
inline Lanes product(Lanes a, Lanes b) {
    a = flushed(a);
    b = flushed(b);
    Lanes r = a * b;
    if (any(at_the_edge(r))) [[unlikely]] for (unsigned i = 0; i < 4; ++i) r[i] = edge(r[i], double(a[i]) * double(b[i]));
    return settled(r, nan_of_product(a, b));
}
inline Lanes quotient(Lanes a, Lanes b) {
    a = flushed(a);
    b = flushed(b);
    Lanes r = a / b;
    if (any(at_the_edge(r))) [[unlikely]] for (unsigned i = 0; i < 4; ++i) r[i] = edge(r[i], double(a[i]) / double(b[i]));
    return settled(r, nan_of_product(a, b));
}

// The order that vmin, vmax and the sorts see: a NaN lies beyond infinity on the side of its sign, and everything below the smallest normal number is one and the same 0. When both are equal the second one is taken.
inline Whole order(Lanes v) {
    const Words w = (Words)v;
    const Words normal = (Words)((w & splat(kInfinity)) != splat(0));
    const Words negative = (Words)((Whole)w < (Whole)splat(0));
    return (Whole)((w ^ (negative & splat(kMagnitude))) & normal);
}
inline Lanes smaller(Lanes a, Lanes b) { return (Lanes)choose((Words)(order(a) < order(b)), (Words)a, (Words)b); }
inline Lanes larger(Lanes a, Lanes b) { return (Lanes)choose((Words)(order(a) > order(b)), (Words)a, (Words)b); }

// ---------------------------------------------------------------------------------------------------- the sum of four products
// Whole numbers, step by step as the unit does it: each product of the two 24-bit significands is kept with two bits more than a float has, and the last of them is also set when something was cut off below; the
// products are moved to the largest exponent, and what falls off there is lost; their sum is exact; its two extra bits are cut off; what is left is rounded to 24 bits, to the nearest and even.
namespace detail {
struct Factor { uint32_t sign, exponent, significand; };
inline Factor factor(uint32_t b) { return {b & kSign, b >> 23 & 255, (b & 0x7FFFFFu) | 0x800000u}; }

// With infinities and NaNs among the operands.
inline float dot_beyond(Lanes s, Lanes t) {
    const Words a = (Words)s, b = (Words)t;
    bool up = false, down = false;
    for (unsigned i = 0; i < 4; ++i) {
        const Factor x = factor(a[i]), y = factor(b[i]);
        if (x.exponent != 255 && y.exponent != 255) continue;
        if (is_nan(a[i]) || is_nan(b[i]) || x.exponent == 0 || y.exponent == 0) return number(kNan);             // infinity times 0 too
        ((x.sign ^ y.sign) ? down : up) = true;
    }
    return number(up && down ? kNan : down ? kSign | kInfinity : kInfinity);
}
}  // namespace detail

inline float dot(Lanes s, Lanes t) {
    const Words a = (Words)s, b = (Words)t;
    uint32_t exponent[4], highest = 0, beyond_numbers = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const uint32_t x = a[i] >> 23 & 255, y = b[i] >> 23 & 255;
        beyond_numbers |= uint32_t(x == 255) | uint32_t(y == 255);
        exponent[i] = x && y ? x + y : 0;
        highest = exponent[i] > highest ? exponent[i] : highest;
    }
    if (beyond_numbers) [[unlikely]] return detail::dot_beyond(s, t);
    int32_t total = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const uint64_t whole = uint64_t((a[i] & 0x7FFFFFu) | 0x800000u) * ((b[i] & 0x7FFFFFu) | 0x800000u);      // 46 bits behind the point
        const uint32_t kept_bits = uint32_t(whole >> 21) | uint32_t((whole & 0x1FFFFFu) != 0);                     // 25
        const uint32_t down = highest - exponent[i];
        const int32_t term = exponent[i] ? int32_t(kept_bits >> (down < 31 ? down : 31)) : 0;
        total += (a[i] ^ b[i]) >> 31 ? -term : term;
    }
    const uint32_t sign = total < 0 ? kSign : 0;
    uint32_t m = (total < 0 ? 0u - uint32_t(total) : uint32_t(total)) >> 2;                                       // 23 bits behind the point, below 2^27
    if (m == 0) return number(sign);
    const int top = 31 - __builtin_clz(m);
    int e = int(highest) + top - 150;                                                                             // the exponent field of the result
    if (top > 23) {
        const unsigned by = unsigned(top - 23);
        const uint32_t rest = m & ((1u << by) - 1), half = 1u << (by - 1);
        m >>= by;
        if (rest > half || (rest == half && (m & 1))) ++m;
        if (m >> 24) { m >>= 1; ++e; }
    } else {
        m <<= 23 - top;
    }
    if (e <= 0) return number(sign);
    if (e >= 255) return number(sign | kInfinity);
    return number(sign | uint32_t(e) << 23 | (m & 0x7FFFFFu));
}

// ---------------------------------------------------------------------------------------------------- instructions, lane by lane
// A lane for which a prefix asks for something that the operand does not have is 0.
inline Result vadd(unsigned n, Lanes s, Lanes t, Prefix p = {}) { return finish(without(sum(source(s, n, p.s), source(t, n, p.t)), beyond(n, p.s) | beyond(n, p.t)), n, p.d); }
inline Result vsub(unsigned n, Lanes s, Lanes t, Prefix p = {}) { return finish(without(difference(source(s, n, p.s), source(t, n, p.t)), beyond(n, p.s) | beyond(n, p.t)), n, p.d); }
inline Result vmul(unsigned n, Lanes s, Lanes t, Prefix p = {}) { return finish(without(product(source(s, n, p.s), source(t, n, p.t)), beyond(n, p.s) | beyond(n, p.t)), n, p.d); }
inline Result vmin(unsigned n, Lanes s, Lanes t, Prefix p = {}) { return finish(without(smaller(source(s, n, p.s), source(t, n, p.t)), beyond(n, p.s) | beyond(n, p.t)), n, p.d); }
inline Result vmax(unsigned n, Lanes s, Lanes t, Prefix p = {}) { return finish(without(larger(source(s, n, p.s), source(t, n, p.t)), beyond(n, p.s) | beyond(n, p.t)), n, p.d); }

// One lane after the other: the prefixes only reach the last one.
inline Result vdiv(unsigned n, Lanes s, Lanes t, Prefix p = {}) {
    for (unsigned i = n; i < 4; ++i) t[i] = 1.0f;
    const uint32_t lost = (beyond(1, p.s) | beyond(1, p.t)) << (n - 1);
    return finish(without(quotient(last_source(s, n, p.s), last_source(t, n, p.t)), lost), n, for_last_lane(p.d, n));
}

inline Result vmov(unsigned n, Lanes s, Prefix p = {}) { return finish(source(s, n, p.s), n, p.d); }
inline Result vabs(unsigned n, Lanes s, Prefix p = {}) { return finish(source(s, n, p.s | absolute_word(15)), n, p.d); }                 // of a constant: the other four
inline Result vneg(unsigned n, Lanes s, Prefix p = {}) { return finish(source(s, n, p.s | negative_word(15)), n, p.d); }                 // of what a prefix negates: negated all the same
inline Result vsat0(unsigned n, Lanes s, Prefix p = {}) {
    s = source(s, n, p.s);
    for (unsigned i = 0; i < n; ++i) s[i] = clamp(s[i], 0.0f, 1.0f);
    return finish(s, n, p.d);
}
inline Result vsat1(unsigned n, Lanes s, Prefix p = {}) {
    s = source(s, n, p.s);
    for (unsigned i = 0; i < n; ++i) s[i] = clamp(s[i], -1.0f, 1.0f);
    return masked(s, p.d);
}

// 1 - x: the 1 is a constant that the t prefix makes, so its sign bits still count, and its bits for "without sign" make it 1/3.
inline Result vocp(unsigned n, Lanes s, Prefix p = {}) {
    const Lanes minus = source(s, n, p.s | negative_word(15)), one = source(same(0), n, rewritten(p.t, kAnyLane, constants_word(Constant::one)));
    const Words is = nans((Words)minus);
    const Lanes d = (Lanes)choose(is, (Words)minus & splat(kMagnitude), (Words)sum(one, minus));                                         // the NaN of an operand comes out positive, with its bits
    return finish(without(d, beyond(n, p.s) | beyond(n, p.t)), n, p.d);
}
// (1 - x, x) for each lane, between 0 and 1. From n lanes to 2n.
inline Result vsocp(unsigned n, Lanes s, Prefix p = {}) {
    const Lanes x = source(s, 2 * n, rewritten(p.s, kAnyLane | negative_word(15), lanes_word(0, 0, 1, 1) | negative_word(flags(1, 0, 1, 0))));
    const Lanes one = source(same(0), 2 * n, rewritten(p.t, kAnyLane, constants_word(Constant::one, Constant::zero, Constant::one, Constant::zero)));
    Lanes d = sum(one, x);
    for (unsigned i = 0; i < 2 * n; ++i) d[i] = clamp(d[i], 0.0f, 1.0f);
    return masked(d, p.d);
}

// Butterflies: x + y, x - y, z + w, z - w, and x + z, y + w, x - z, y - w. The second operand is the first one with its lanes exchanged.
inline Result vbfy1(unsigned n, Lanes s, Prefix p = {}) {
    return finish(sum(source(s, n, p.s | negative_word(flags(0, 1, 0, 1))), source(s, n, rewritten(p.t, kAnyLane, lanes_word(1, 0, 3, 2)))), n, p.d);
}
inline Result vbfy2(unsigned n, Lanes s, Prefix p = {}) {
    return finish(sum(source(s, n, p.s | negative_word(flags(0, 0, 1, 1))), source(s, n, rewritten(p.t, kAnyLane, lanes_word(2, 3, 0, 1)))), n, p.d);
}

// ---- with one number for all lanes, which the t prefix sees in the lane that is the row of its register: its constants depend on that
inline Lanes scale_of(float t, unsigned lane, uint32_t prefix) {
    if (prefix == kInOrder) return same(t);
    Lanes v = {0, 0, 0, 0};
    v[lane & 3] = t;
    return source(v, 4, rewritten(prefix, kAnyLane, lanes_word(lane & 3, lane & 3, lane & 3, lane & 3)));
}
inline Result vscl(unsigned n, Lanes s, Lanes t, unsigned row, Prefix p = {}) { return finish(product(source(s, n, p.s), scale_of(t[0], row, p.t)), n, p.d); }

// Half a cross product: y * z', z * x', x * y'.
inline Result vcrs(Lanes s, Lanes t, Prefix p = {}) {
    const Lanes a = source(s, 3, rewritten(p.s, 0x3F, lanes_word(1, 2, 0, 0))), b = source(t, 3, rewritten(p.t, 0x3F, lanes_word(2, 0, 1, 0)));
    return finish(product(a, b), 3, p.d);
}

// ---------------------------------------------------------------------------------------------------- sums of products. The prefixes see four lanes, and those that the operand does not have are 0
inline Result one_lane(float d, uint32_t prefix) { return finish(Lanes{d, 0, 0, 0}, 1, prefix); }
inline Result vdot(Lanes s, Lanes t, Prefix p = {}) { return one_lane(dot(source(s, 4, p.s), source(t, 4, p.t)), p.d); }
// The last lane of s counts as 1.
inline Result vhdp(unsigned n, Lanes s, Lanes t, Prefix p = {}) {
    return one_lane(dot(source(s, 4, rewritten(p.s, 3u << 2 * (n - 1), constant_word(n - 1, Constant::one))), source(t, 4, p.t)), p.d);
}
inline Result vdet(Lanes s, Lanes t, Prefix p = {}) {                                                              // x * y' - y * x'
    Lanes a = source(s, 4, p.s);
    a[1] = number(bits(a[1]) ^ kSign);
    return one_lane(dot(a, source(t, 4, rewritten(p.t, 0xF, lanes_word(1, 0, 0, 0)))), p.d);
}
inline Result vfad(Lanes s, Prefix p = {}) { return one_lane(dot(source(s, 4, p.s), source(same(0), 4, rewritten(p.t, kAnyLane, constants_word(Constant::one)))), p.d); }
inline Result vavg(unsigned n, Lanes s, Prefix p = {}) {
    const uint32_t part = constants_word(n == 2 ? Constant::half : n == 3 ? Constant::third : Constant::fourth);
    return one_lane(dot(source(s, 4, p.s), source(same(0), 4, rewritten(p.t, kAnyLane | absolute_word(15), part))), p.d);
}
// The cross product. Only the last sum goes through the prefixes, and d reaches only its lane.
inline Result vcrsp(Lanes s, Lanes t, Prefix p = {}) {
    const auto minus = [](float v) { return number(bits(v) ^ kSign); };
    Lanes d = {0, 0, 0, 0};
    d[0] = dot(s, Lanes{0, t[2], minus(t[1]), 0});
    d[1] = dot(s, Lanes{minus(t[2]), 0, t[0], 0});
    d[2] = dot(source(s, 4, p.s), source(t, 4, rewritten(p.t, kAnyLane | negative_word(15), lanes_word(1, 0, 3, 2) | negative_word(flags(0, 1, 0, 0)))));
    return finish(d, 3, for_last_lane(p.d, 3));
}
// The product of two quaternions (x, y, z, w).
inline Result vqmul(Lanes s, Lanes t, Prefix p = {}) {
    const auto minus = [](float v) { return number(bits(v) ^ kSign); };
    Lanes d = {0, 0, 0, 0};
    d[0] = dot(s, Lanes{t[3], t[2], minus(t[1]), t[0]});
    d[1] = dot(s, Lanes{minus(t[2]), t[3], t[0], t[1]});
    d[2] = dot(s, Lanes{t[1], minus(t[0]), t[3], t[2]});
    d[3] = dot(source(s, 4, p.s), source(t, 4, rewritten(p.t, kAnyLane | negative_word(15), lanes_word(0, 1, 2, 3) | negative_word(flags(1, 1, 1, 0)))));
    return finish(d, 4, for_last_lane(p.d, 4));
}

// ---------------------------------------------------------------------------------------------------- sorts: each lane against another one of the same operand
// `other`: the lanes that they are compared with. In `first` lanes the smaller of the two goes (vsrt1, vsrt2) or the larger (vsrt3, vsrt4), in the others the opposite.
inline Result sorted(Lanes s, uint32_t other, unsigned first, bool rising, Prefix p) {
    const Lanes a = source(s, 4, p.s), b = source(s, 4, rewritten(p.t, kAnyLane, other));
    const Words here = {first & 1 ? ~0u : 0u, first & 2 ? ~0u : 0u, first & 4 ? ~0u : 0u, first & 8 ? ~0u : 0u};
    // When both are equal (two zeros with different signs) the lane with the smaller one keeps its own, and the lane with the larger one gets the other's: both end up with the same bits
    const Lanes low = smaller(b, a), high = larger(a, b);
    return finish((Lanes)choose(rising ? here : ~here, (Words)low, (Words)high), 4, p.d);
}
inline Result vsrt1(Lanes s, Prefix p = {}) { return sorted(s, lanes_word(1, 0, 3, 2), flags(1, 0, 1, 0), true, p); }
inline Result vsrt2(Lanes s, Prefix p = {}) { return sorted(s, lanes_word(3, 2, 1, 0), flags(1, 1, 0, 0), true, p); }
inline Result vsrt3(Lanes s, Prefix p = {}) { return sorted(s, lanes_word(1, 0, 3, 2), flags(1, 0, 1, 0), false, p); }
inline Result vsrt4(Lanes s, Prefix p = {}) { return sorted(s, lanes_word(3, 2, 1, 0), flags(1, 1, 0, 0), false, p); }

}  // namespace nue::legacy::mips::ops::vfpu
