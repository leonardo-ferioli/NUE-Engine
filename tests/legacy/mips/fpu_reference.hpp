// The floating point of the Nintendo 64 and the PSP worked out with whole numbers, for the tests of ops/fpu.hpp: no operation of the host's floating point, so its modes and habits cannot hide in both the
// question and the answer. A finite result is kept exactly (or with a note that something smaller follows) and rounded once, by the definition of the four modes in IEEE 754. The rules around it (NaN, small results,
// flags) are those that the head of ops/fpu.hpp states.
#pragma once

#include <cstdint>
#include <cstdio>

namespace fpu_reference {

struct Shape { int fraction, sign, bias; uint64_t top; };                                   // bits of the fraction, place of the sign, the exponent's bias, the exponent field of infinity
inline constexpr Shape kSingle = {23, 31, 127, 255}, kDouble = {52, 63, 1023, 2047};
enum class Console { nintendo64, psp };
enum : uint32_t { kInexact = 1, kUnderflow = 2, kOverflow = 4, kDivisionByZero = 8, kInvalid = 16 };
struct Result { uint64_t bits; uint32_t exceptions; };

inline uint64_t infinity(const Shape& s) { return s.top << s.fraction; }
inline uint64_t without_sign(const Shape& s, uint64_t v) { return v & ~(uint64_t(1) << s.sign); }
inline bool negative(const Shape& s, uint64_t v) { return v >> s.sign & 1; }
inline bool nan(const Shape& s, uint64_t v) { return without_sign(s, v) > infinity(s); }
inline uint64_t signed_bits(const Shape& s, bool minus, uint64_t v) { return v | uint64_t(minus) << s.sign; }

// (mantissa + a little) * 2^exponent: `more` says that there is a little, less than one.
struct Value { bool negative; int exponent; uint64_t mantissa; bool more; };

inline Value unpack(const Shape& s, uint64_t v) {
    const uint64_t field = v >> s.fraction & s.top, fraction = v & ((uint64_t(1) << s.fraction) - 1);
    if (field == 0) return {negative(s, v), 1 - s.bias - s.fraction, fraction, false};
    return {negative(s, v), int(field) - s.bias - s.fraction, fraction | uint64_t(1) << s.fraction, false};
}

// mantissa / 2^drop as a whole number, rounded. drop >= 1.
inline uint64_t cut(uint64_t mantissa, bool more, int drop, unsigned mode, bool minus) {
    const uint64_t kept = drop >= 64 ? 0 : mantissa >> drop, rest = drop >= 64 ? mantissa : mantissa & ((uint64_t(1) << drop) - 1), half = drop > 64 ? 0 : uint64_t(1) << (drop - 1);
    const bool any = rest || more, middle = drop <= 64 && rest == half && !more, above = drop <= 64 && (rest > half || (rest == half && more));
    const bool away = mode == 0 ? above || (middle && (kept & 1)) : mode == 1 ? false : mode == 2 ? any && !minus : any && minus;
    return kept + away;
}

struct Rounded { uint64_t bits; bool small, overflow; };                                    // small: below the normal numbers after rounding without a limit to the exponent
inline Rounded round(const Shape& s, Value v, unsigned mode) {
    if (!v.mantissa) return {signed_bits(s, v.negative, 0), false, false};
    while (!(v.mantissa >> 63)) { v.mantissa <<= 1; --v.exponent; }                         // whoever sets `more` gives at least 58 bits: what follows them stays far below the cut
    const int digits = s.fraction + 1, lowest = 1 - s.bias, e = v.exponent + 63;
    const uint64_t m = cut(v.mantissa, v.more, 64 - digits, mode, v.negative);
    const int after = e + int(m >> digits);
    if (after > s.bias) {
        const bool away = mode == 0 || mode == (v.negative ? 3u : 2u);
        return {signed_bits(s, v.negative, infinity(s) - (away ? 0 : 1)), false, true};
    }
    const uint64_t all = e < lowest ? cut(v.mantissa, v.more, 64 - digits + lowest - e, mode, v.negative) : (uint64_t(e - lowest + 1) << s.fraction) + (m - (uint64_t(1) << s.fraction));
    return {signed_bits(s, v.negative, all), after < lowest, false};
}

// ---------------------------------------------------------------------------------------------------- exact operations on finite numbers that are not zero
inline Value product(const Value& a, const Value& b) {
    const uint64_t a0 = uint32_t(a.mantissa), a1 = a.mantissa >> 32, b0 = uint32_t(b.mantissa), b1 = b.mantissa >> 32;
    const uint64_t low = a0 * b0, middle = a1 * b0 + (low >> 32), other = a0 * b1 + uint32_t(middle);
    uint64_t bottom = other << 32 | uint32_t(low), top = a1 * b1 + (middle >> 32) + (other >> 32);
    int exponent = a.exponent + b.exponent;
    bool more = false;
    while (top) { more = more || (bottom & 1); bottom = bottom >> 1 | top << 63; top >>= 1; ++exponent; }
    return {a.negative != b.negative, exponent, bottom, more};
}
inline Value aligned(Value v) { while (!(v.mantissa >> 52)) { v.mantissa <<= 1; --v.exponent; } return v; }                  // 53 digits
inline Value quotient(Value a, Value b) {
    a = aligned(a);
    b = aligned(b);
    uint64_t rest = a.mantissa, digits = 0;
    for (int k = 0; k <= 60; ++k) {
        digits <<= 1;
        if (rest >= b.mantissa) { digits |= 1; rest -= b.mantissa; }
        rest <<= 1;
    }
    return {a.negative != b.negative, a.exponent - b.exponent - 60, digits, rest != 0};
}
inline Value sum(Value a, Value b) {
    a = aligned(a);
    b = aligned(b);
    if (a.exponent < b.exponent || (a.exponent == b.exponent && a.mantissa < b.mantissa)) { const Value t = a; a = b; b = t; }
    int distance = a.exponent - b.exponent;
    const int room = distance < 10 ? distance : 10;
    a.mantissa <<= room;
    a.exponent -= room;
    distance -= room;
    bool more = false;
    for (; distance && b.mantissa; --distance) { more = more || (b.mantissa & 1); b.mantissa >>= 1; }
    if (a.negative == b.negative) return {a.negative, a.exponent, a.mantissa + b.mantissa, more};
    return {a.negative, a.exponent, a.mantissa - b.mantissa - (more ? 1 : 0), more};
}
inline Value root(Value v) {
    while (!(v.mantissa >> 62)) { v.mantissa <<= 1; --v.exponent; }
    if (v.exponent & 1) {
        if (v.mantissa >> 63) { v.mantissa >>= 1; ++v.exponent; }                          // nothing is lost: the mantissa had 53 digits at the most
        else { v.mantissa <<= 1; --v.exponent; }
    }
    uint64_t rest = 0, digits = 0;
    for (int k = 0; k < 58; ++k) {                                                          // one digit of the root for two of the number, as on paper
        rest = rest << 2 | (k < 32 ? v.mantissa >> (62 - 2 * k) & 3 : 0);
        const uint64_t trial = digits << 2 | 1;
        digits <<= 1;
        if (rest >= trial) { rest -= trial; digits |= 1; }
    }
    return {false, v.exponent / 2 - 26, digits, rest != 0};
}

// ---------------------------------------------------------------------------------------------------- with the rules of the consoles
inline Result made_nan(const Shape& s, Console console, uint64_t a, uint64_t b) {
    const uint64_t top = uint64_t(1) << (s.fraction - 1);
    if (console == Console::nintendo64) return {infinity(s) | (top - 1), kInvalid};
    return {nan(s, a) ? a | top : nan(s, b) ? b | top : infinity(s) | top, kInvalid};
}
inline Result finish(const Shape& s, Console console, const Value& v, uint32_t fcr31, bool keeps_small) {
    const unsigned mode = fcr31 & 3;
    const Rounded r = round(s, v, mode);
    if (r.overflow) return {r.bits, without_sign(s, r.bits) == infinity(s) ? uint32_t(kOverflow | kInexact) : 0u};
    if (!r.small || !(fcr31 >> 24 & 1) || keeps_small) return {r.bits, 0};
    const bool away = console == Console::nintendo64 && mode == (v.negative ? 3u : 2u);
    return {signed_bits(s, v.negative, away ? uint64_t(1) << s.fraction : 0), kUnderflow | kInexact};
}
// + - * / and r, the root of a
inline Result calculate(const Shape& s, Console console, char operation, uint64_t a, uint64_t b, uint32_t fcr31) {
    const uint64_t ma = without_sign(s, a), mb = without_sign(s, b), inf = infinity(s);
    if (nan(s, a) || (operation != 'r' && nan(s, b))) return made_nan(s, console, a, operation == 'r' ? a : b);
    const bool sa = negative(s, a), sb = negative(s, b) != (operation == '-');
    switch (operation) {
    case 'r':
        if (ma == 0) return {a, 0};
        if (sa) return made_nan(s, console, a, a);
        if (ma == inf) return {a, 0};
        return finish(s, console, root(unpack(s, a)), fcr31, false);
    case '*':
        if (ma == inf || mb == inf) return ma == 0 || mb == 0 ? made_nan(s, console, a, b) : Result{signed_bits(s, sa != sb, inf), 0};
        if (ma == 0 || mb == 0) return {signed_bits(s, sa != sb, 0), 0};
        return finish(s, console, product(unpack(s, a), unpack(s, b)), fcr31, false);
    case '/':
        if ((ma == inf && mb == inf) || (ma == 0 && mb == 0)) return made_nan(s, console, a, b);
        if (ma == inf) return {signed_bits(s, sa != sb, inf), 0};
        if (mb == 0) return {signed_bits(s, sa != sb, inf), kDivisionByZero};
        if (ma == 0 || mb == inf) return {signed_bits(s, sa != sb, 0), 0};
        return finish(s, console, quotient(unpack(s, a), unpack(s, b)), fcr31, false);
    default: {
        const uint64_t c = signed_bits(s, sb, mb);                                          // the sign of a difference turned round
        if (ma == inf && mb == inf && sa != sb) return made_nan(s, console, a, b);
        if (ma == inf) return {a, 0};
        if (mb == inf) return {c, 0};
        if ((ma == 0 && mb == 0 && sa != sb) || (ma && ma == mb && sa != sb)) return {signed_bits(s, (fcr31 & 3) == 3, 0), 0};      // nothing is left: +0, and -0 when rounding down
        if (ma == 0 && mb == 0) return {a, 0};
        const bool alone = ma == 0 || mb == 0;
        const Value v = ma == 0 ? unpack(s, c) : mb == 0 ? unpack(s, a) : sum(unpack(s, a), unpack(s, c));
        return finish(s, console, v, fcr31, console == Console::psp && alone);
    }
    }
}
inline Result narrow(uint64_t v, uint32_t fcr31) {                                                                     // a double as a single, Nintendo 64
    if (nan(kDouble, v)) return made_nan(kSingle, Console::nintendo64, 0, 0);
    const bool minus = negative(kDouble, v);
    if (without_sign(kDouble, v) == infinity(kDouble)) return {signed_bits(kSingle, minus, infinity(kSingle)), 0};
    if (without_sign(kDouble, v) == 0) return {signed_bits(kSingle, minus, 0), 0};
    return finish(kSingle, Console::nintendo64, unpack(kDouble, v), fcr31, false);
}
inline Result widen(uint64_t v) {
    if (nan(kSingle, v)) return made_nan(kDouble, Console::nintendo64, 0, 0);
    const bool minus = negative(kSingle, v);
    if (without_sign(kSingle, v) == infinity(kSingle)) return {signed_bits(kDouble, minus, infinity(kDouble)), 0};
    return {round(kDouble, unpack(kSingle, v), 0).bits, 0};
}
inline Result from_whole(const Shape& s, int64_t v, uint32_t fcr31) { return {round(s, {v < 0, 0, v < 0 ? 0 - uint64_t(v) : uint64_t(v), false}, fcr31 & 3).bits, 0}; }
// To a whole number of 32 or 64 bits.
inline Result to_whole(const Shape& s, uint64_t v, unsigned width, unsigned mode) {
    const uint64_t mask = width == 64 ? ~uint64_t(0) : 0xFFFFFFFFull, high = mask >> 1, low = high + 1;
    if (nan(s, v)) return {high, kInvalid};
    const bool minus = negative(s, v);
    const Result outside = {minus ? low : high, kInvalid};
    if (without_sign(s, v) == infinity(s)) return outside;
    const Value x = unpack(s, v);
    uint64_t size = x.mantissa;
    if (x.exponent < 0) size = cut(size, false, -x.exponent, mode, minus);
    else for (int k = 0; k < x.exponent && size; ++k) { if (size >> 63) return outside; size <<= 1; }
    if (size > (minus ? low : high)) return outside;
    return {(minus ? 0 - size : size) & mask, 0};
}
// One of the sixteen conditions, by its number.
inline Result compare(const Shape& s, unsigned condition, uint64_t a, uint64_t b) {
    if (nan(s, a) || nan(s, b)) {
        const uint64_t top = uint64_t(1) << (s.fraction - 1);
        const bool raises = (condition & 8) || (nan(s, a) && (a & top)) || (nan(s, b) && (b & top));
        return {condition & 1, raises ? uint32_t(kInvalid) : 0u};
    }
    const auto order = [&](uint64_t v) { const int64_t m = int64_t(without_sign(s, v)); return negative(s, v) ? -m : m; };     // the bits of a number grow with it, and both zeros are 0
    const int64_t x = order(a), y = order(b);
    return {((condition & 2) && x == y) || ((condition & 4) && x < y), 0};
}

// Counts what differs, and shows the first few.
struct Tally {
    unsigned looked = 0, wrong = 0;
    void see(const char* what, uint64_t a, uint64_t b, uint32_t fcr31, uint64_t got, uint64_t expected, uint32_t raised, uint32_t expected_raised) {
        ++looked;
        if (got == expected && raised == expected_raised) return;
        if (++wrong <= 12)
            std::printf("  %s %016llx %016llx, fcr31 %08x: %016llx instead of %016llx, exceptions %02x instead of %02x\n", what, (unsigned long long)a, (unsigned long long)b, unsigned(fcr31), (unsigned long long)got,
                        (unsigned long long)expected, unsigned(raised), unsigned(expected_raised));
    }
};

// Operands: every kind of number at its edges, and random ones whose exponents are near enough to each other to matter.
inline constexpr uint32_t kSingles[] = {
    0x00000000, 0x80000000, 0x00000001, 0x80000001, 0x00400000, 0x80400000, 0x007FFFFF, 0x807FFFFF, 0x00800000, 0x80800000, 0x00800001, 0x00800003, 0x00FFFFFE, 0x00FFFFFF, 0x80FFFFFF, 0x01000000,
    0x1F800000, 0x20000000, 0x33800000, 0xB3800001, 0x3EFFFFFF, 0x3F000000, 0xBF000000, 0x3F7FFFFF, 0x3F800000, 0xBF800000, 0x3F800001, 0x3FC00000, 0x40200000, 0x40400000, 0xC0600000, 0x4B7FFFFF,
    0x4B800000, 0x4B800001, 0x4E800000, 0x4EFFFFFF, 0x4F000000, 0xCF000000, 0xCF000001, 0x5EFFFFFF, 0x5F000000, 0xDF000000, 0x7E800000, 0x7F000000, 0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000,
    0x7F800001, 0x7FBFFFFF, 0x7FC00000, 0xFFC00000, 0x7FFFFFFF, 0xFF812345};
inline constexpr uint64_t kDoubles[] = {
    0x0000000000000000, 0x8000000000000000, 0x0000000000000001, 0x8000000000000001, 0x0008000000000000, 0x000FFFFFFFFFFFFF, 0x0010000000000000, 0x8010000000000000, 0x0010000000000001, 0x001FFFFFFFFFFFFF,
    0x801FFFFFFFFFFFFF, 0x1FF0000000000000, 0x3690000000000000, 0x3800000000000000, 0x380FFFFFC0000000, 0x380FFFFFE0000000, 0x380FFFFFF0000000, 0xB80FFFFFF0000001, 0x3810000000000000, 0x3CA0000000000000,
    0x3FDFFFFFFFFFFFFF, 0x3FE0000000000000, 0x3FEFFFFFFFFFFFFF, 0x3FF0000000000000, 0xBFF0000000000000, 0x3FF0000010000000, 0x3FF0000030000000, 0x3FF0000000000001, 0x3FF8000000000000, 0xC004000000000000,
    0x4008000000000000, 0x41DFFFFFFFC00000, 0x41DFFFFFFFE00000, 0x41DFFFFFFFD00000, 0x41E0000000000000, 0xC1E0000000000000, 0xC1E0000000100000, 0xC1E0000000200000, 0x4330000000000001, 0x433FFFFFFFFFFFFF,
    0x4340000000000000, 0x43DFFFFFFFFFFFFF, 0x43E0000000000000, 0xC3E0000000000000, 0xC3E0000000000001, 0x47EFFFFFE0000000, 0x47EFFFFFF0000000, 0x47F0000000000000, 0x7FE0000000000000, 0x7FEFFFFFFFFFFFFF,
    0xFFEFFFFFFFFFFFFF, 0x7FF0000000000000, 0xFFF0000000000000, 0x7FF0000000000001, 0x7FF7FFFFFFFFFFFF, 0x7FF8000000000000, 0xFFF8000000000000, 0xFFF123456789ABCD};
struct Random {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint64_t next() { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state; }
    // A pair of one shape. A third of them near one, a third near the smallest normal number, a third anywhere.
    void pair(const Shape& s, uint64_t* a, uint64_t* b) {
        const uint64_t which = next() % 3, bits = uint64_t(1) << s.sign | (((uint64_t(1) << s.sign) - 1));
        const auto field = [&](uint64_t base, uint64_t spread) { return (base + next() % spread) << s.fraction; };
        const auto rest = [&] { return next() & bits & ~(s.top << s.fraction); };
        const uint64_t few = s.fraction / 2, one = uint64_t(s.bias);
        if (which == 0) { *a = rest() | field(one - few, 2 * few); *b = rest() | field(one - few, 2 * few); }
        else if (which == 1) { *a = rest() | field(0, 2 * few); *b = rest() | field(next() & 1 ? 0 : one - few, 2 * few); }
        else { *a = next() & bits; *b = next() & bits; }
    }
};

}  // namespace fpu_reference
