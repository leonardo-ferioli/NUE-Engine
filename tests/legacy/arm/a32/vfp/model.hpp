// VFPv2 a second time, for the tests: every number is a whole one times a power of two, worked out exactly and rounded once, as ARM's manual of the console's processor tells it
// (DDI 0360F). It uses no arithmetic of the host's floating point, so the host's mode is nothing to it, and it shares nothing with vfp.h. All six cumulative flags are here,
// although vfp.h keeps three. a32/vfp_vectors holds it against what a console answered.
#pragma once
#include <cstdint>
#include <initializer_list>

namespace vfp_test {

enum : uint32_t { kInvalid = 1, kDivision = 2, kOverflow = 4, kUnderflow = 8, kInexact = 16, kInputTooSmall = 128 };
inline constexpr uint32_t kKept = kInvalid | kDivision | kOverflow;                             // by vfp.h
inline constexpr uint32_t kFlush = 1u << 24, kDefaultNan = 1u << 25;

struct Format { int bits, fraction, bias; };
inline constexpr Format kSingle{32, 23, 127}, kDouble{64, 52, 1023};
constexpr uint64_t sign_of(Format f) { return uint64_t(1) << (f.bits - 1); }
constexpr uint64_t size_of(Format f, uint64_t w) { return w & (sign_of(f) - 1); }
constexpr uint64_t infinity(Format f) { return ((uint64_t(1) << (f.bits - 1 - f.fraction)) - 1) << f.fraction; }
constexpr uint64_t quiet_bit(Format f) { return uint64_t(1) << (f.fraction - 1); }
constexpr uint64_t default_nan(Format f) { return infinity(f) | quiet_bit(f); }
constexpr bool is_nan(Format f, uint64_t w) { return size_of(f, w) > infinity(f); }

class Vfp {
public:
    using Whole = unsigned __int128;
    explicit Vfp(uint32_t mode) : fpscr(mode) {}
    uint32_t fpscr;

    uint64_t add(Format f, uint64_t n, uint64_t m) { return sum(f, n, m, false); }
    uint64_t sub(Format f, uint64_t n, uint64_t m) { return sum(f, n, m, true); }
    uint64_t mul(Format f, uint64_t n, uint64_t m) { return product(f, n, m, false); }
    uint64_t nmul(Format f, uint64_t n, uint64_t m) { return product(f, n, m, true); }
    // The manual: "the final result is identical to the equivalent sequence of operations executed in sequence".
    uint64_t mla(Format f, uint64_t d, uint64_t n, uint64_t m) { const uint64_t p = mul(f, n, m); return add(f, d, p); }
    uint64_t mls(Format f, uint64_t d, uint64_t n, uint64_t m) { const uint64_t p = mul(f, n, m); return sub(f, d, p); }
    uint64_t nmls(Format f, uint64_t d, uint64_t n, uint64_t m) { const uint64_t p = mul(f, n, m); return sub(f, p, d); }
    uint64_t nmla(Format f, uint64_t d, uint64_t n, uint64_t m) { const uint64_t p = nmul(f, n, m); return sub(f, p, d); }

    uint64_t div(Format f, uint64_t n, uint64_t m) {
        if (is_nan(f, n) || is_nan(f, m)) return nan(f, n, m);
        const Number a = read(f, n), b = read(f, m);
        const bool negative = a.negative != b.negative;
        if ((a.infinite && b.infinite) || (a.zero() && b.zero())) return invalid(f);
        if (a.infinite) return signed_(f, negative, infinity(f));
        if (b.infinite || a.zero()) return signed_(f, negative, 0);
        if (b.zero()) { fpscr |= kDivision; return signed_(f, negative, infinity(f)); }
        // Long division, one bit after the other: 64 bits below the point are more than any format has.
        const Number x = full(a), y = full(b);
        const Whole numerator = x.whole << 64;
        Whole quotient = 0, rest = 0;
        for (int k = 127; k >= 0; --k) {
            rest = rest << 1 | (numerator >> k & 1);
            if (rest >= y.whole) { rest -= y.whole; quotient |= Whole(1) << k; }
        }
        return rounded(f, {negative, false, quotient, x.exponent - y.exponent - 64, rest != 0});
    }
    uint64_t sqrt(Format f, uint64_t m) {
        if (is_nan(f, m)) return nan(f, m, m);
        const Number a = read(f, m);
        if (a.zero()) return signed_(f, a.negative, 0);
        if (a.negative) return invalid(f);
        if (a.infinite) return infinity(f);
        const Number x = full(a);
        const int up = (x.exponent & 1) ? 71 : 72;                                              // so that what is left of the exponent can be halved
        const Whole square = x.whole << up;
        Whole root = 0;
        for (int k = 63; k >= 0; --k) if (const Whole more = root | Whole(1) << k; more * more <= square) root = more;
        return rounded(f, {false, false, root, (x.exponent - up) / 2, root * root != square});
    }

    uint64_t between(Format to, Format from, uint64_t m) {                                      // single to double, or double to single
        if (is_nan(from, m)) {
            if (!(m & quiet_bit(from))) fpscr |= kInvalid;
            if (fpscr & kDefaultNan) return default_nan(to);
            const uint64_t payload = m & (quiet_bit(from) - 1);
            return signed_(to, m & sign_of(from), default_nan(to) | (to.fraction > from.fraction ? payload << (to.fraction - from.fraction) : payload >> (from.fraction - to.fraction)));
        }
        const Number a = read(from, m);
        return a.infinite ? signed_(to, a.negative, infinity(to)) : a.zero() ? signed_(to, a.negative, 0) : rounded(to, a);
    }
    uint64_t from_integer(Format to, uint32_t v, bool has_sign) {
        const bool negative = has_sign && v >> 31;
        return v ? rounded(to, {negative, false, negative ? (Whole(1) << 32) - v : Whole(v), 0, false}) : 0;
    }
    uint32_t to_integer(Format from, uint64_t m, bool has_sign, bool by_mode) {
        if (is_nan(from, m)) { fpscr |= kInvalid; return 0; }
        const Number a = read(from, m);
        const Whole limit = a.negative ? (has_sign ? Whole(1) << 31 : 0) : has_sign ? (Whole(1) << 31) - 1 : (Whole(1) << 32) - 1;
        Whole whole = 0;
        bool inexact = false;
        if (a.infinite || (a.whole && a.exponent > 40)) whole = Whole(1) << 40;                 // too large, whatever it is
        else whole = at(a, 0, by_mode ? fpscr >> 22 & 3 : 3, inexact);
        if (whole > limit) { fpscr |= kInvalid; whole = limit; }
        else if (inexact) fpscr |= kInexact;
        return a.negative ? 0 - uint32_t(whole) : uint32_t(whole);
    }
    void compare(Format f, uint64_t d, uint64_t m, bool any_nan) {
        fpscr &= 0x0FFFFFFF;
        if (is_nan(f, d) || is_nan(f, m)) {
            if (any_nan || signals(f, d) || signals(f, m)) fpscr |= kInvalid;
            fpscr |= 3u << 28;
            return;
        }
        for (const uint64_t w : {d, m}) read(f, w);                                            // only for the flag of a small number
        const int64_t a = order(f, d), b = order(f, m);
        fpscr |= a < b ? 8u << 28 : a == b ? 6u << 28 : 2u << 28;
    }

private:
    struct Number {                                                                             // whole * 2^exponent, and less than one unit of that more when `more`
        bool negative = false, infinite = false;
        Whole whole = 0;
        int exponent = 0;
        bool more = false;
        bool zero() const { return !infinite && !whole && !more; }
    };
    static uint64_t signed_(Format f, bool negative, uint64_t size) { return negative ? sign_of(f) | size : size; }
    static bool signals(Format f, uint64_t w) { return is_nan(f, w) && !(w & quiet_bit(f)); }
    static int top(Whole v) { int n = -1; for (; v; v >>= 1) ++n; return n; }
    static Number full(Number a) { const int up = 52 - top(a.whole); a.whole <<= up; a.exponent -= up; return a; }                           // 53 bits, whatever the format
    uint64_t invalid(Format f) { fpscr |= kInvalid; return default_nan(f); }

    uint64_t nan(Format f, uint64_t n, uint64_t m) {
        for (const uint64_t w : {n, m}) if (!is_nan(f, w)) read(f, w);                          // a small number beside a NaN counts as one
        if (signals(f, n) || signals(f, m)) fpscr |= kInvalid;
        if (fpscr & kDefaultNan) return default_nan(f);
        return (signals(f, n) ? n : signals(f, m) ? m : is_nan(f, n) ? n : m) | quiet_bit(f);
    }
    Number read(Format f, uint64_t w) {
        const bool negative = w & sign_of(f);
        const uint64_t size = size_of(f, w), fraction = size & ((uint64_t(1) << f.fraction) - 1);
        const int exponent = int(size >> f.fraction);
        if (size == infinity(f)) return {negative, true, 0, 0, false};
        if (exponent) return {negative, false, fraction | uint64_t(1) << f.fraction, exponent - f.bias - f.fraction, false};
        if (fraction && (fpscr & kFlush)) { fpscr |= kInputTooSmall; return {}; }               // positive zero
        return {negative, false, fraction, 1 - f.bias - f.fraction, false};
    }
    int64_t order(Format f, uint64_t w) const {                                                 // numbers as integers of the same order
        const uint64_t size = size_of(f, w);
        if ((fpscr & kFlush) && size < uint64_t(1) << f.fraction) return 0;
        return w & sign_of(f) ? -int64_t(size) : int64_t(size);
    }

    // The size of a in units of 2^unit, rounded to a whole number. The caller knows that it fits.
    static Whole at(const Number& a, int unit, uint32_t mode, bool& inexact) {
        const int down = unit - a.exponent;
        Whole kept = 0, half = 1, rest = 0;                                                     // rest against half a unit; `more` counts as a little above
        if (down <= 0) { kept = a.whole << -down; rest = 0; }
        else if (down < 128) { kept = a.whole >> down; rest = a.whole & ((Whole(1) << down) - 1); half = Whole(1) << (down - 1); }
        else { rest = a.whole ? 1 : 0; half = 2; }
        inexact = rest || a.more;
        const bool above = rest > half || (rest == half && down > 0 && a.more), tie = rest == half && down > 0 && !a.more;
        const bool up = mode == 0 ? above || (tie && (kept & 1)) : mode == 1 ? inexact && !a.negative : mode == 2 ? inexact && a.negative : false;
        return kept + up;
    }
    uint64_t rounded(Format f, const Number& a) {
        const int exponent = a.exponent + top(a.whole), least = 1 - f.bias;                     // between 2^exponent and twice that
        if (exponent < least && (fpscr & kFlush)) { fpscr |= kUnderflow; return 0; }            // before it is rounded, and positive zero
        const uint32_t mode = fpscr >> 22 & 3;
        int unit = (exponent < least ? least : exponent) - f.fraction;
        bool inexact = false;
        Whole kept = at(a, unit, mode, inexact);
        if (kept >> (f.fraction + 1)) { kept >>= 1; ++unit; }
        if (inexact) fpscr |= kInexact;
        if (!(kept >> f.fraction)) {                                                            // too small, and still that after rounding
            if (inexact) fpscr |= kUnderflow;
            return signed_(f, a.negative, uint64_t(kept));
        }
        if (unit + f.fraction > f.bias) {
            fpscr |= kOverflow | kInexact;
            const bool stays = mode == 3 || (mode == 1 && a.negative) || (mode == 2 && !a.negative);
            return signed_(f, a.negative, infinity(f) - stays);
        }
        return signed_(f, a.negative, (uint64_t(unit + f.fraction + f.bias) << f.fraction) + uint64_t(kept) - (uint64_t(1) << f.fraction));
    }

    uint64_t sum(Format f, uint64_t n, uint64_t m, bool subtract) {
        if (is_nan(f, n) || is_nan(f, m)) return nan(f, n, m);
        Number a = read(f, n), b = read(f, m);
        b.negative = b.negative != subtract;
        if (a.infinite || b.infinite) {
            if (a.infinite && b.infinite && a.negative != b.negative) return invalid(f);
            return signed_(f, a.infinite ? a.negative : b.negative, infinity(f));
        }
        if (a.zero() && b.zero()) return signed_(f, a.negative == b.negative ? a.negative : (fpscr >> 22 & 3) == 2, 0);
        if (a.zero()) return rounded(f, b);
        if (b.zero()) return rounded(f, a);
        a = full(a);
        b = full(b);
        if (a.exponent < b.exponent || (a.exponent == b.exponent && a.whole < b.whole)) { const Number other = a; a = b; b = other; }        // a is the larger one
        constexpr int kRoom = 70;                                                               // below the larger one; what lies lower still is only there or not
        const int apart = a.exponent - b.exponent;
        a.whole <<= kRoom;
        a.exponent -= kRoom;
        bool more = false;
        if (apart <= kRoom) b.whole <<= kRoom - apart;
        else if (apart < kRoom + 64) { more = b.whole & ((Whole(1) << (apart - kRoom)) - 1); b.whole >>= apart - kRoom; }
        else { more = true; b.whole = 0; }
        if (a.negative == b.negative) return rounded(f, {a.negative, false, a.whole + b.whole, a.exponent, more});
        const Whole left = a.whole - b.whole - more;                                            // one unit less, and what is missing from it
        if (!left && !more) return signed_(f, (fpscr >> 22 & 3) == 2, 0);
        return rounded(f, {a.negative, false, left, a.exponent, more});
    }
    uint64_t product(Format f, uint64_t n, uint64_t m, bool negate) {
        if (is_nan(f, n) || is_nan(f, m)) {
            const uint64_t out = nan(f, n, m);
            return negate && !(fpscr & kDefaultNan) ? out ^ sign_of(f) : out;
        }
        const Number a = read(f, n), b = read(f, m);
        const bool negative = a.negative != b.negative;
        if (a.infinite || b.infinite) return a.zero() || b.zero() ? invalid(f) : signed_(f, negative != negate, infinity(f));
        if (a.zero() || b.zero()) return signed_(f, negative != negate, 0);
        const uint64_t out = rounded(f, {negative, false, a.whole * b.whole, a.exponent + b.exponent, false});                               // first rounded, then turned round
        const bool flushed = (fpscr & kFlush) && !size_of(f, out);
        return negate && !flushed ? out ^ sign_of(f) : out;
    }
};

}  // namespace vfp_test
