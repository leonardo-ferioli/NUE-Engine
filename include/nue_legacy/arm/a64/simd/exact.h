// What Advanced SIMD adds to the floating point of float_exact.h: fmulx, fabd, the steps and estimates of reciprocals, the rounding of fcvtxn, comparisons lane by lane.
// In whole numbers, with the flags of FPSR, from the pseudocode of ARM's manual (DDI 0487, shared/functions/float). simd.h uses it when a port asks for the flags
// (A64_FLOAT_STATUS), and the tests hold everything else against it.
#pragma once
#include "nue_legacy/arm/a64/float_exact.h"

namespace nue::legacy::arm::a64_exact {

template <class W> inline W two(bool minus) { return W(zero<W>(minus) | W(W(Bits<W>::kBias + 1) << Bits<W>::kFraction)); }
inline bool infinity_by_zero(const Number& a, const Number& b) {
    return (a.kind == Number::Infinity && b.kind == Number::Zero) || (a.kind == Number::Zero && b.kind == Number::Infinity);
}

template <class W> inline W mulx(W n, W m, uint64_t fpcr, uint32_t& status) {                 // infinity times 0 is 2
    const Number a = unpack(n, fpcr, status), b = unpack(m, fpcr, status);
    return infinity_by_zero(a, b) ? two<W>(a.minus != b.minus) : mul(n, m, fpcr, status);
}
template <class W> inline W abd(W n, W m, uint64_t fpcr, uint32_t& status) { return W(sub(n, m, fpcr, status) & W(~Bits<W>::kSign)); }    // of a NaN as well

// 2 - n * m, and (3 - n * m) / 2, rounded once. n is turned round before anything else, a NaN too.
template <class W, bool kRoot> inline W step(W n, W m, uint64_t fpcr, uint32_t& status) {
    n = negated(n);
    const Number a = unpack(n, fpcr, status), b = unpack(m, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n, m)) return r;
    const Number start = kRoot ? number(false, -1, 3) : number(false, 1, 1);
    if (infinity_by_zero(a, b)) { uint32_t none = 0; return pack<W>(start, 0, none); }
    const bool minus = a.minus != b.minus;
    if (a.kind == Number::Infinity || b.kind == Number::Infinity) return infinity<W>(minus);
    if (a.kind == Number::Zero || b.kind == Number::Zero) return sum<W>(start, Number{Number::Zero, minus}, fpcr, status);
    Number p = product(a, b);
    p.exponent -= kRoot;
    return sum<W>(start, p, fpcr, status);
}
template <class W> inline W recps(W n, W m, uint64_t fpcr, uint32_t& status) { return step<W, false>(n, m, fpcr, status); }
template <class W> inline W rsqrts(W n, W m, uint64_t fpcr, uint32_t& status) { return step<W, true>(n, m, fpcr, status); }

// ---- estimates: 8 bits behind the point, from 9 bits of the operand
inline uint32_t recip_estimate(uint32_t a) {                                                  // a from 256 to 511, for 0.5 to 1; the result the same, for 1 to 2
    a = a * 2 + 1;
    return ((1u << 19) / a + 1) / 2;
}
inline uint32_t recip_sqrt_estimate(uint32_t a) {                                             // a from 128 to 511, for 0.25 to 1
    if (a < 256) a = a * 2 + 1;
    else a = ((a >> 1 << 1) + 1) * 2;
    uint32_t b = 512;
    while (uint64_t(a) * (b + 1) * (b + 1) < (uint64_t(1) << 28)) ++b;
    return (b + 1) / 2;
}
inline uint32_t urecpe(uint32_t n) { return n >> 31 ? recip_estimate(n >> 23) << 23 : 0xFFFFFFFF; }
inline uint32_t ursqrte(uint32_t n) { return n >> 30 ? recip_sqrt_estimate(n >> 23) << 23 : 0xFFFFFFFF; }

template <class W> inline W recpe(W n, uint64_t fpcr, uint32_t& status) {
    using B = Bits<W>;
    const Number a = unpack(n, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n)) return r;
    if (a.kind == Number::Infinity) return zero<W>(a.minus);
    if (a.kind == Number::Zero) return status |= kDivisionByZero, infinity<W>(a.minus);
    if (a.exponent < -B::kBias - 1) {                                                         // the reciprocal is larger than the largest number
        const Rounding mode = rounding_of(fpcr);
        status |= kOverflow | kInexact;
        return mode == Nearest || mode == (a.minus ? Down : Up) ? infinity<W>(a.minus) : W(zero<W>(a.minus) | W(B::kInfinity - 1));
    }
    if ((fpcr & kFlush) && a.exponent >= B::kBias - 1) return status |= kUnderflow, zero<W>(a.minus);       // it would be a small number
    const uint32_t estimate = recip_estimate(uint32_t(a.significand >> (kTop - 8)));          // 1 and 8 bits of it
    // 2^exponent * [1, 2) has a reciprocal of 2^(-exponent - 1) * (1, 2].
    const int field = -a.exponent - 1 + B::kBias;
    const W fraction = W(W(estimate & 255) << (B::kFraction - 8));
    if (field > 0) return W(zero<W>(a.minus) | W(W(field) << B::kFraction) | fraction);
    return W(zero<W>(a.minus) | W(W(B::kHidden | fraction) >> (1 - field)));                  // small: the bits that go are 0
}
template <class W> inline W rsqrte(W n, uint64_t fpcr, uint32_t& status) {
    using B = Bits<W>;
    const Number a = unpack(n, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n)) return r;
    if (a.kind == Number::Zero) return status |= kDivisionByZero, infinity<W>(a.minus);
    if (a.minus) return invalid<W>(status);
    if (a.kind == Number::Infinity) return 0;
    const bool odd = a.exponent & 1;                                                          // the operand is 4^half times 0.5 to 1 for these, times 0.25 to 0.5 for the others
    const uint32_t estimate = recip_sqrt_estimate(uint32_t(a.significand >> (kTop - (odd ? 8 : 7))));
    const int half = (a.exponent + (odd ? 1 : 2)) / 2;                                        // both sums are even
    return W(W(W(B::kBias - half) << B::kFraction) | W(W(estimate & 255) << (B::kFraction - 8)));
}
// The exponent turned round, for frecpx.
template <class W> inline W recpx(W n, uint64_t fpcr, uint32_t& status) {
    using B = Bits<W>;
    unpack(n, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n)) return r;
    const W field = W(n & B::kInfinity);
    return W((n & B::kSign) | (field ? W(field ^ B::kInfinity) : W(B::kInfinity - B::kHidden)));
}
// fcvtxn: what is cut off leaves a 1 in the last bit, so that a second rounding, to a smaller format, comes out right.
inline uint32_t convert_to_odd(uint64_t n, uint64_t fpcr, uint32_t& status) {
    const Number a = unpack(n, fpcr, status);
    if (a.kind != Number::Finite) { uint32_t again = 0; const uint32_t r = convert<uint32_t>(n, fpcr, again); return status |= again, r; }
    uint32_t raised = 0;
    const uint32_t r = pack<uint32_t>(a, TowardsZero, fpcr, raised);
    status |= raised;
    return r | uint32_t((raised & kInexact) != 0);
}

// ---- fcmeq, fcmge, fcmgt; facge and facgt compare the sizes
enum Relation : uint32_t { Equal, GreaterOrEqual, Greater };
template <class W> inline bool holds(Relation relation, bool sizes, W n, W m, uint64_t fpcr, uint32_t& status) {
    if (sizes) n = W(n & W(~Bits<W>::kSign)), m = W(m & W(~Bits<W>::kSign));
    const uint32_t flags = compare(n, m, relation != Equal, fpcr, status);                    // 8 less, 6 equal, 2 greater, 3 no order
    return relation == Equal ? flags == 6 : flags == 2 || (relation == GreaterOrEqual && flags == 6);
}

}  // namespace nue::legacy::arm::a64_exact
