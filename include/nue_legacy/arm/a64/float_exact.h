// The floating point of the 64-bit ARM processor in whole numbers: every operation with its result, in each mode of FPCR, and the cumulative flags of FPSR that it raises.
// Written from the pseudocode of ARM's manual (DDI 0487, shared/functions/float). No operation of the host's floating point is used, so neither its modes nor a compiler
// that calculates with constants can change an answer.
//
// It is slow: tens of nanoseconds an operation. float.h uses it when a port asks for the flags (A64_FLOAT_STATUS), and the tests hold everything else against it.
// Values are words: uint16_t half, uint32_t single, uint64_t double.
#pragma once
#include <bit>
#include <cstdint>

namespace nue::legacy::arm::a64_exact {

enum Status : uint32_t { kInvalid = 1, kDivisionByZero = 2, kOverflow = 4, kUnderflow = 8, kInexact = 16, kSmallInput = 128 };       // bits of FPSR
enum Rounding : uint32_t { Nearest, Up, Down, TowardsZero, Away };                          // the first four as FPCR has them; Away: to the nearest, halves away from zero
inline constexpr uint64_t kFlush = 1u << 24, kDefaultNan = 1u << 25, kOtherHalf = 1u << 26;  // bits of FPCR. kOtherHalf: halves without infinities and NaN
inline Rounding rounding_of(uint64_t fpcr) { return Rounding(fpcr >> 22 & 3); }

using Wide = unsigned __int128;

template <class W> struct Format;
template <> struct Format<uint16_t> { static constexpr int kFraction = 10, kBias = 15; };
template <> struct Format<uint32_t> { static constexpr int kFraction = 23, kBias = 127; };
template <> struct Format<uint64_t> { static constexpr int kFraction = 52, kBias = 1023; };
template <class W> struct Bits : Format<W> {
    using Format<W>::kFraction, Format<W>::kBias;
    static constexpr int kSize = sizeof(W) * 8;
    static constexpr W kSign = W(W(1) << (kSize - 1)), kHidden = W(W(1) << kFraction), kInfinity = W(W(2 * kBias + 1) << kFraction), kQuiet = W(kHidden >> 1), kNan = W(kInfinity | kQuiet);
    static constexpr bool nan(W v) { return W(v & ~kSign) > kInfinity; }
    static constexpr bool signals(W v) { return nan(v) && !(v & kQuiet); }
};

// (-1)^minus * significand * 2^(exponent - 125), the significand from 2^125 to less than 2^126. What was lost below its last bit is one bit set there.
struct Number {
    enum Kind : uint8_t { Zero, Finite, Infinity, Nan } kind = Zero;
    bool minus = false;
    int exponent = 0;
    Wide significand = 0;
};
inline constexpr int kTop = 125;
inline int highest(Wide v) { const uint64_t high = uint64_t(v >> 64); return high ? 127 - std::countl_zero(high) : 63 - std::countl_zero(uint64_t(v)); }
inline Wide shifted_down(Wide v, int by) { return by <= 0 ? v : by > 127 ? Wide(v != 0) : v >> by | Wide((v & ((Wide(1) << by) - 1)) != 0); }
inline Number number(bool minus, int exponent, Wide v) {                                    // v * 2^exponent, v not 0
    const int top = highest(v);
    return {Number::Finite, minus, exponent + top, top > kTop ? shifted_down(v, top - kTop) : v << (kTop - top)};
}

template <class W> inline Number unpack(W v, uint64_t fpcr, uint32_t& status) {
    using B = Bits<W>;
    const bool minus = v & B::kSign;
    const W size = v & W(~B::kSign), fraction = v & W(B::kHidden - 1);
    const int exponent = int(size >> B::kFraction);
    if (!size) return {Number::Zero, minus};
    if (!exponent) {
        if (sizeof(W) != 2 && (fpcr & kFlush)) return status |= kSmallInput, Number{Number::Zero, minus};
        return number(minus, 1 - B::kBias - B::kFraction, fraction);
    }
    if (size >= B::kInfinity && !(sizeof(W) == 2 && (fpcr & kOtherHalf))) return {fraction ? Number::Nan : Number::Infinity, minus};
    return number(minus, exponent - B::kBias - B::kFraction, Wide(B::kHidden | fraction));
}
template <class W> inline W zero(bool minus) { return minus ? Bits<W>::kSign : W(0); }
template <class W> inline W infinity(bool minus) { return W(zero<W>(minus) | Bits<W>::kInfinity); }
template <class W> inline W invalid(uint32_t& status) { status |= kInvalid; return Bits<W>::kNan; }

// Is the whole number `whole`, of which `rest` out of 2^dropped was cut off, to be one more?
inline bool rounds_up(Rounding mode, bool minus, bool odd, Wide rest, int dropped) {
    if (!rest) return false;
    const Wide half = Wide(1) << (dropped - 1);
    switch (mode) {
        case Nearest: return rest > half || (rest == half && odd);
        case Up: return !minus;
        case Down: return minus;
        case Away: return rest >= half;
        default: return false;
    }
}

template <class W> inline W pack(const Number& v, Rounding mode, uint64_t fpcr, uint32_t& status) {
    using B = Bits<W>;
    const W sign = zero<W>(v.minus);
    const bool other_half = sizeof(W) == 2 && (fpcr & kOtherHalf);
    const int below = 1 - B::kBias - v.exponent;                                            // the powers of two that a denormal result loses
    if (sizeof(W) != 2 && below > 0 && (fpcr & kFlush)) return status |= kUnderflow, sign;   // decided before anything is rounded
    const bool to_infinity = mode == Nearest || (mode == Up && !v.minus) || (mode == Down && v.minus);
    const auto too_large = [&]() -> W {
        if (other_half) return status |= kInvalid, W(sign | 0x7FFF);
        status |= kOverflow | kInexact;
        return W(sign | (to_infinity ? B::kInfinity : W(B::kInfinity - 1)));
    };
    if (v.exponent > B::kBias + 1) return too_large();
    // The hidden bit adds 1 to the exponent field, and a carry out of the rounding goes there by itself.
    const int dropped = kTop - B::kFraction + (below > 0 ? below : 0);
    uint64_t word = below > 0 ? 0 : uint64_t(v.exponent + B::kBias - 1) << B::kFraction;
    bool rest = true;
    if (dropped > 127) word += rounds_up(mode, v.minus, false, 1, 2);                       // less than half of the smallest number there is
    else {
        const Wide lost = v.significand & ((Wide(1) << dropped) - 1);
        const uint64_t whole = uint64_t(v.significand >> dropped);
        rest = lost != 0;
        word += whole + rounds_up(mode, v.minus, whole & 1, lost, dropped);
    }
    if (word >= (other_half ? uint64_t(0x8000) : uint64_t(B::kInfinity))) return too_large();
    if (rest) status |= below > 0 ? kUnderflow | kInexact : kInexact;
    return W(sign | W(word));
}
template <class W> inline W pack(const Number& v, uint64_t fpcr, uint32_t& status) { return pack<W>(v, rounding_of(fpcr), fpcr, status); }

// ---- NaN: the first operand that signals, made quiet, or else the first that is one
template <class W, class... Rest> inline bool take_nan(W& result, uint64_t fpcr, uint32_t& status, W first, Rest... rest) {
    using B = Bits<W>;
    const W all[] = {first, W(rest)...};
    const W* chosen = nullptr;
    for (const W& v : all) if (!chosen && B::signals(v)) chosen = &v, status |= kInvalid;
    for (const W& v : all) if (!chosen && B::nan(v)) chosen = &v;
    if (!chosen) return false;
    result = fpcr & kDefaultNan ? B::kNan : W(*chosen | B::kQuiet);
    return true;
}

// ---- arithmetic
template <class W> inline W sum(const Number& a, const Number& b, uint64_t fpcr, uint32_t& status) {        // of two numbers that are neither infinite nor NaN
    if (a.kind == Number::Zero && b.kind == Number::Zero) return zero<W>(a.minus == b.minus ? a.minus : rounding_of(fpcr) == Down);
    if (a.kind == Number::Zero) return pack<W>(b, fpcr, status);
    if (b.kind == Number::Zero) return pack<W>(a, fpcr, status);
    const Number &large = a.exponent >= b.exponent ? a : b, &small = a.exponent >= b.exponent ? b : a;
    const Wide x = large.significand, y = shifted_down(small.significand, large.exponent - small.exponent);
    if (large.minus == small.minus) return pack<W>(number(large.minus, large.exponent - kTop, x + y), fpcr, status);
    if (x == y) return zero<W>(rounding_of(fpcr) == Down);
    return pack<W>(number(x > y ? large.minus : small.minus, large.exponent - kTop, x > y ? x - y : y - x), fpcr, status);
}
inline Number product(const Number& a, const Number& b) {                                   // of two finite numbers of at most 53 bits: exact
    return number(a.minus != b.minus, a.exponent + b.exponent - 2 * 62, Wide(uint64_t(a.significand >> 63)) * uint64_t(b.significand >> 63));
}

template <class W> inline W add(W n, W m, uint64_t fpcr, uint32_t& status) {
    const Number a = unpack(n, fpcr, status), b = unpack(m, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n, m)) return r;
    if (a.kind == Number::Infinity) return b.kind == Number::Infinity && a.minus != b.minus ? invalid<W>(status) : infinity<W>(a.minus);
    if (b.kind == Number::Infinity) return infinity<W>(b.minus);
    return sum<W>(a, b, fpcr, status);
}
template <class W> inline W sub(W n, W m, uint64_t fpcr, uint32_t& status) {                // a NaN keeps its sign, so this is not an addition of -m
    return Bits<W>::nan(m) ? add(n, m, fpcr, status) : add(n, W(m ^ Bits<W>::kSign), fpcr, status);
}
template <class W> inline W mul(W n, W m, uint64_t fpcr, uint32_t& status) {
    const Number a = unpack(n, fpcr, status), b = unpack(m, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n, m)) return r;
    const bool minus = a.minus != b.minus;
    if (a.kind == Number::Infinity || b.kind == Number::Infinity) return a.kind == Number::Zero || b.kind == Number::Zero ? invalid<W>(status) : infinity<W>(minus);
    if (a.kind == Number::Zero || b.kind == Number::Zero) return zero<W>(minus);
    return pack<W>(product(a, b), fpcr, status);
}
template <class W> inline W nmul(W n, W m, uint64_t fpcr, uint32_t& status) { return W(mul(n, m, fpcr, status) ^ Bits<W>::kSign); }        // rounded, then turned round
template <class W> inline W div(W n, W m, uint64_t fpcr, uint32_t& status) {
    const Number a = unpack(n, fpcr, status), b = unpack(m, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n, m)) return r;
    const bool minus = a.minus != b.minus;
    if (a.kind == b.kind && a.kind != Number::Finite) return invalid<W>(status);            // 0 / 0, infinity / infinity
    if (a.kind == Number::Infinity) return infinity<W>(minus);
    if (b.kind == Number::Zero) return status |= kDivisionByZero, infinity<W>(minus);
    if (a.kind == Number::Zero || b.kind == Number::Infinity) return zero<W>(minus);
    uint64_t rest = uint64_t(a.significand >> 63), by = uint64_t(b.significand >> 63);      // 63 bits each
    Wide q = 0;
    for (int bit = 0; bit < 70; ++bit) {
        q <<= 1;
        if (rest >= by) rest -= by, q |= 1;
        rest <<= 1;
    }
    return pack<W>(number(minus, a.exponent - b.exponent - 70, q << 1 | Wide(rest != 0)), fpcr, status);
}
template <class W> inline W sqrt(W n, uint64_t fpcr, uint32_t& status) {
    const Number a = unpack(n, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n)) return r;
    if (a.kind == Number::Zero) return zero<W>(a.minus);
    if (a.minus) return invalid<W>(status);
    if (a.kind == Number::Infinity) return n;
    const bool odd = (a.exponent - kTop) & 1;
    Wide rest = odd ? a.significand << 1 : a.significand, root = 0;
    for (Wide bit = Wide(1) << 126; bit; bit >>= 2) {
        if (rest >= root + bit) rest -= root + bit, root = (root >> 1) + bit;
        else root >>= 1;
    }
    return pack<W>(number(false, (a.exponent - kTop - odd) / 2 - 1, root << 1 | Wide(rest != 0)), fpcr, status);
}
// a + n * m, rounded once.
template <class W> inline W fused(W a, W n, W m, uint64_t fpcr, uint32_t& status) {
    using B = Bits<W>;
    const Number c = unpack(a, fpcr, status), x = unpack(n, fpcr, status), y = unpack(m, fpcr, status);
    const bool nothing = (x.kind == Number::Infinity && y.kind == Number::Zero) || (x.kind == Number::Zero && y.kind == Number::Infinity);
    W r;
    if (take_nan(r, fpcr, status, a, n, m)) return nothing && !B::signals(a) ? invalid<W>(status) : r;
    const bool minus = x.minus != y.minus, large = x.kind == Number::Infinity || y.kind == Number::Infinity;
    if (nothing || (c.kind == Number::Infinity && large && c.minus != minus)) return invalid<W>(status);
    if (c.kind == Number::Infinity || large) return infinity<W>(large ? minus : c.minus);
    return sum<W>(c, x.kind == Number::Zero || y.kind == Number::Zero ? Number{Number::Zero, minus} : product(x, y), fpcr, status);
}
template <class W> inline W negated(W v) { return W(v ^ Bits<W>::kSign); }                  // a NaN as well
template <class W> inline W madd(W n, W m, W a, uint64_t fpcr, uint32_t& status) { return fused(a, n, m, fpcr, status); }
template <class W> inline W msub(W n, W m, W a, uint64_t fpcr, uint32_t& status) { return fused(a, negated(n), m, fpcr, status); }
template <class W> inline W nmadd(W n, W m, W a, uint64_t fpcr, uint32_t& status) { return fused(negated(a), negated(n), m, fpcr, status); }
template <class W> inline W nmsub(W n, W m, W a, uint64_t fpcr, uint32_t& status) { return fused(negated(a), n, m, fpcr, status); }

// ---- the larger and the smaller. The forms with `number` give way to a number when the other operand is a quiet NaN
template <class W> inline bool less(W n, W m) {                                              // by value, neither is NaN
    using B = Bits<W>;
    const auto place = [](W v) { return v & B::kSign ? -int64_t(v & W(~B::kSign)) : int64_t(v); };
    return place(n) < place(m);
}
template <class W, bool kLarger, bool kNumber> inline W extreme(W n, W m, uint64_t fpcr, uint32_t& status) {
    using B = Bits<W>;
    if (kNumber) {
        const bool a = B::nan(n) && !B::signals(n), b = B::nan(m) && !B::signals(m);
        if (a != b) (a ? n : m) = infinity<W>(kLarger);
    }
    const Number a = unpack(n, fpcr, status), b = unpack(m, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n, m)) return r;
    if (a.kind == Number::Zero) n = zero<W>(a.minus);
    if (b.kind == Number::Zero) m = zero<W>(b.minus);
    if (a.kind == Number::Zero && b.kind == Number::Zero) return kLarger ? W(n & m) : W(n | m);
    return less(n, m) == kLarger ? m : n;
}
template <class W> inline W max(W n, W m, uint64_t fpcr, uint32_t& status) { return extreme<W, true, false>(n, m, fpcr, status); }
template <class W> inline W min(W n, W m, uint64_t fpcr, uint32_t& status) { return extreme<W, false, false>(n, m, fpcr, status); }
template <class W> inline W maxnm(W n, W m, uint64_t fpcr, uint32_t& status) { return extreme<W, true, true>(n, m, fpcr, status); }
template <class W> inline W minnm(W n, W m, uint64_t fpcr, uint32_t& status) { return extreme<W, false, true>(n, m, fpcr, status); }

// N, Z, C and V as four bits. fcmpe takes every NaN for an invalid operation, fcmp those that signal.
template <class W> inline uint32_t compare(W n, W m, bool any_nan, uint64_t fpcr, uint32_t& status) {
    using B = Bits<W>;
    const Number a = unpack(n, fpcr, status), b = unpack(m, fpcr, status);
    if (a.kind == Number::Nan || b.kind == Number::Nan) {
        if (any_nan || B::signals(n) || B::signals(m)) status |= kInvalid;
        return 3;
    }
    if (a.kind == Number::Zero) n = 0;
    if (b.kind == Number::Zero) m = 0;
    return n == m ? 6 : less(n, m) ? 8 : 2;
}

// ---- whole numbers
struct Whole { Wide size; bool rest; };
inline Whole to_whole(const Number& v, Rounding mode) {                                      // of a finite number below 2^66
    if (v.exponent < -1) return {Wide(rounds_up(mode, v.minus, false, 1, 2)), true};
    const int dropped = kTop - v.exponent;
    const Wide whole = v.significand >> dropped, lost = v.significand & ((Wide(1) << dropped) - 1);
    return {whole + rounds_up(mode, v.minus, whole & 1, lost, dropped), lost != 0};
}
// frint*: `exact` is frintx, the only one that says when it changed the number.
template <class W> inline W round_integral(W n, Rounding mode, bool exact, uint64_t fpcr, uint32_t& status) {
    const Number a = unpack(n, fpcr, status);
    W r;
    if (take_nan(r, fpcr, status, n)) return r;
    if (a.kind == Number::Zero) return zero<W>(a.minus);
    if (a.kind == Number::Infinity || a.exponent >= Bits<W>::kFraction) return n;
    const Whole v = to_whole(a, mode);
    if (v.rest && exact) status |= kInexact;
    if (!v.size) return zero<W>(a.minus);
    uint32_t none = 0;
    return pack<W>(number(a.minus, 0, v.size), TowardsZero, fpcr, none);
}
// To an integer of `bits` bits with `fbits` of them behind the point. What does not fit becomes the nearest one that does, and NaN 0: an invalid operation, both.
template <class W> inline uint64_t to_integer(W n, uint32_t fbits, uint32_t bits, bool is_unsigned, Rounding mode, uint64_t fpcr, uint32_t& status) {
    Number a = unpack(n, fpcr, status);
    if (a.kind == Number::Nan) return status |= kInvalid, 0;
    if (a.kind == Number::Zero) return 0;
    a.exponent += int(fbits);
    const uint64_t mask = bits == 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1, top = uint64_t(1) << (bits - 1);
    const Wide largest = is_unsigned ? a.minus ? 0 : mask : a.minus ? top : top - 1;
    const Whole v = a.kind == Number::Infinity || a.exponent > 64 ? Whole{Wide(1) << 100, true} : to_whole(a, mode);
    if (v.size > largest) status |= kInvalid;
    else if (v.rest) status |= kInexact;
    const uint64_t size = uint64_t(v.size > largest ? largest : v.size);
    return (a.minus ? 0 - size : size) & mask;
}
template <class W> inline W from_integer(uint64_t v, uint32_t fbits, uint32_t bits, bool is_unsigned, uint64_t fpcr, uint32_t& status) {
    if (bits == 32) v = is_unsigned ? uint64_t(uint32_t(v)) : uint64_t(int64_t(int32_t(v)));
    if (!v) return 0;
    const bool minus = !is_unsigned && v >> 63;
    return pack<W>(number(minus, -int(fbits), minus ? 0 - v : v), fpcr, status);
}

// ---- between half, single and double
template <class To, class From> inline To convert(From n, uint64_t fpcr, uint32_t& status) {
    using B = Bits<From>;
    using R = Bits<To>;
    const Number a = unpack(n, fpcr, status);
    const bool other_half = sizeof(To) == 2 && (fpcr & kOtherHalf);
    const To sign = zero<To>(a.minus);
    switch (a.kind) {
        case Number::Nan:
            if (B::signals(n) || other_half) status |= kInvalid;
            if (other_half) return sign;
            if (fpcr & kDefaultNan) return R::kNan;
            if constexpr (R::kFraction > B::kFraction) return To(sign | R::kNan | To(n & (B::kHidden - 1)) << (R::kFraction - B::kFraction));
            else return To(sign | R::kNan | To((n & (B::kHidden - 1)) >> (B::kFraction - R::kFraction)));
        case Number::Infinity:
            if (other_half) return status |= kInvalid, To(sign | 0x7FFF);
            return infinity<To>(a.minus);
        case Number::Zero: return sign;
        default: return pack<To>(a, fpcr, status);
    }
}

}  // namespace nue::legacy::arm::a64_exact
