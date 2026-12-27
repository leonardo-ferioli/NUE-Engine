// The PlayStation 2's floating point once more, written another way than ops/ee_float.hpp: numbers as doubles, which hold every value and every sum here exactly, and the adders of the multiplier and the divider one
// column at a time. What the tests of the Emotion Engine's floating point compare with where no console has been asked; that it is right itself, the console's records say (test_ee_float_ops.cpp).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace ee_float_reference {

struct Outcome {
    uint32_t bits = 0;
    bool over = false, under = false, lost = false, invalid = false, by_zero = false;       // lost: the product inside a madd was too small
};

inline bool negative(uint32_t v) { return v >> 31 != 0; }
inline int power(uint32_t v) { return int(v >> 23 & 255); }
inline double size(uint32_t v) { return power(v) ? std::ldexp(double((v & 0x7FFFFF) + 0x800000), power(v) - 150) : 0.0; }
inline double value(uint32_t v) { return negative(v) ? -size(v) : size(v); }

// A size that is not zero, cut off after 24 bits. Too small for an exponent: with nothing left, or with the fraction that it would have had
inline Outcome rounded(double exact, bool minus, bool keep_fraction) {
    int exponent = 0;
    const uint32_t mantissa = uint32_t(std::floor(std::ldexp(std::frexp(exact, &exponent), 24)));
    exponent += 126;
    const uint32_t sign = minus ? 0x80000000u : 0;
    Outcome r;
    if (exponent > 255) { r.bits = sign | 0x7FFFFFFF; r.over = true; return r; }
    if (exponent < 1) { r.bits = keep_fraction ? sign | (mantissa - 0x800000) : sign; r.under = true; return r; }
    r.bits = sign | uint32_t(exponent) << 23 | (mantissa - 0x800000);
    return r;
}

inline Outcome add(uint32_t a, uint32_t b) {
    if (size(a) == 0 && size(b) == 0) return {a & b & 0x80000000};
    if (size(a) == 0) return {b};
    if (size(b) == 0) return {a};
    const bool a_first = size(a) >= size(b);
    const uint32_t great = a_first ? a : b, less = a_first ? b : a;
    // The smaller one in units of half the last place of the greater one, and nothing below that
    const double unit = std::ldexp(1.0, power(great) - 151), kept = std::floor(size(less) / unit) * unit;
    const double sum = negative(a) == negative(b) ? size(great) + kept : size(great) - kept;
    if (sum == 0) return {};
    return rounded(sum, negative(great), true);
}
inline Outcome sub(uint32_t a, uint32_t b) { return add(a, b ^ 0x80000000); }

// ---- adders, one column after the other. Column n is worth 2^n
using Columns = std::array<int, 32>;
struct Two { Columns sum{}, carry{}; };
inline Columns columns(uint32_t v) {
    Columns c{};
    for (size_t n = 0; n < c.size(); ++n) c[n] = int(v >> n & 1);
    return c;
}
inline uint32_t together(const Columns& c) {
    uint32_t v = 0;
    for (size_t n = 0; n < c.size(); ++n) v |= uint32_t(c[n]) << n;
    return v;
}
inline Two adders(const Columns& a, const Columns& b, const Columns& c) {
    Two r;
    for (size_t n = 0; n < a.size(); ++n) {
        const int ones = a[n] + b[n] + c[n];
        r.sum[n] = ones % 2;
        if (n + 1 < a.size()) r.carry[n + 1] = ones / 2;
    }
    return r;
}

// Whether the multiplier's two numbers, cut off below column 15, make another column 15 than the product has
inline bool carry_is_missing(uint32_t a, uint32_t b) {
    std::array<Columns, 8> row;
    std::array<bool, 8> complement{};
    for (int k = 0; k < 8; ++k) {
        const auto bit = [&](int n) { return n < 0 ? 0 : int(b >> n & 1); };
        const int digit = bit(2 * k) + bit(2 * k - 1) - 2 * bit(2 * k + 1);
        complement[size_t(k)] = digit < 0;
        const Columns multiple = columns(a * uint32_t(digit < 0 ? -digit : digit));
        for (int n = 0; n < 32; ++n) row[size_t(k)][size_t(n)] = n < 2 * k ? 0 : digit < 0 ? 1 - multiple[size_t(n - 2 * k)] : multiple[size_t(n - 2 * k)];
    }
    Columns fourth = row[4], fifth = row[5], last = row[7];
    fourth[8] = fourth[9] = fourth[10] = 0;
    fifth[10] = fifth[11] = 0;
    const Two low = adders(row[1], row[2], row[3]);
    Two high = adders(fourth, fifth, row[6]);
    high.carry[11] = row[5][11];
    if (complement[6]) high.carry[12] = 1;
    const int beside = row[5][10] + (complement[5] ? 1 : 0);                                 // two bits in column 10 go in beside row 7, which begins at 14
    last[10] = beside % 2;
    last[11] = beside / 2;
    const Two left = adders(row[0], low.sum, low.carry), right = adders(last, high.sum, high.carry);
    const Two third = adders(left.carry, right.sum, right.carry), end = adders(left.sum, third.sum, third.carry);
    int fifteenth = end.sum[15] + end.carry[15];
    if (complement[7] && end.carry[14]) ++fifteenth;                                         // its one goes in at column 14
    const uint64_t product = uint64_t(a) * b;
    return fifteenth % 2 != int(product >> 15 & 1);
}

inline Outcome mul(uint32_t a, uint32_t b) {
    const bool minus = negative(a) != negative(b);
    if (size(a) == 0 || size(b) == 0) return {minus ? 0x80000000u : 0u};
    const uint32_t ma = (a & 0x7FFFFF) + 0x800000, mb = (b & 0x7FFFFF) + 0x800000;
    const double units = double(ma) * double(mb) - (carry_is_missing(ma, mb) ? 32768.0 : 0.0);
    return rounded(std::ldexp(units, power(a) + power(b) - 300), minus, false);
}
// acc + a * b, or - with `minus`
inline Outcome madd(uint32_t acc, bool acc_over, uint32_t a, uint32_t b, bool minus) {
    Outcome product = mul(a, b);
    if (minus) product.bits ^= 0x80000000;
    Outcome r;
    if (product.over) { r.bits = product.bits; r.over = true; }
    else if (acc_over) { r.bits = acc; r.over = true; }
    else r = add(acc, product.bits);
    r.lost = product.under;
    return r;
}

// ---- the divider: 25 digits of 1, 0 and -1
template <class Multiple> inline int64_t digits(uint32_t number, Multiple multiple) {
    Two remainder;
    remainder.sum = columns(number);
    int64_t found = 0;
    int digit = 1;
    for (int place = 24; place >= 0; --place) {
        const int64_t taken = multiple(found, digit * (int64_t(1) << place)) * digit;         // with its sign
        found += digit * (int64_t(1) << place);
        Columns first = remainder.carry, row = columns(0);
        if (digit) row = columns(uint32_t(-taken - (digit > 0 ? 1 : 0)));                     // -taken = its complement + 1; the 1 goes into the lowest column of the carry
        if (digit > 0) first[0] = 1;
        const Two next = adders(remainder.sum, first, row);
        // the eight upper columns of both, as one number with a sign
        const Two& looked = digit ? next : remainder;
        const int whole = int(int8_t(uint8_t((together(looked.sum) >> 24) + (together(looked.carry) >> 24))));
        const bool half = looked.sum[23] || looked.carry[23];
        digit = whole >= 1 || (whole == 0 && half) ? 1 : whole <= -2 ? -1 : 0;
        remainder.sum = columns(together(next.sum) << 1);
        remainder.carry = columns(together(next.carry) << 1);
    }
    return found;
}
inline Outcome silent(Outcome r) {                                                            // too large and too small are not reported by the divider
    r.over = r.under = false;
    return r;
}
inline Outcome div(uint32_t a, uint32_t b) {
    const bool minus = negative(a) != negative(b);
    const uint32_t sign = minus ? 0x80000000u : 0;
    Outcome r;
    if (size(b) == 0) {
        r.bits = sign | 0x7FFFFFFF;
        (size(a) == 0 ? r.invalid : r.by_zero) = true;
        return r;
    }
    if (size(a) == 0) return {sign};
    const int64_t divisor = int64_t((b & 0x7FFFFF) + 0x800000) * 4;
    const int64_t quotient = digits(((a & 0x7FFFFF) + 0x800000) * 4, [&](int64_t, int64_t) { return divisor; });
    return silent(rounded(std::ldexp(double(quotient), power(a) - power(b) - 24), minus, false));
}
inline Outcome root(uint32_t v) {
    Outcome r;
    r.invalid = negative(v);
    if (size(v) == 0) return r;
    // v = m * 2^e with an even e
    const bool twice = (power(v) - 127) % 2 != 0;
    const int64_t found = digits(((v & 0x7FFFFF) + 0x800000) * (twice ? 4 : 2), [](int64_t before, int64_t digit) { return 2 * before + digit; });
    const Outcome exact = rounded(std::ldexp(double(found), (power(v) - 127 - (twice ? 1 : 0)) / 2 - 24), false, false);
    r.bits = exact.bits;
    return r;
}
inline Outcome rsqrt(uint32_t a, uint32_t b) {
    const Outcome below = root(b);
    Outcome r = div(a, below.bits);
    r.invalid = r.invalid || below.invalid;
    return r;
}

// ---- order: as numbers, and as bits (every pattern its own number, -0 before 0)
inline double bit_value(uint32_t v) { return negative(v) ? -double(v & 0x7FFFFFFF) - 1 : double(v); }
inline uint32_t maximum(uint32_t a, uint32_t b) { return bit_value(a) > bit_value(b) ? a : b; }
inline uint32_t minimum(uint32_t a, uint32_t b) { return bit_value(a) < bit_value(b) ? a : b; }

// ---- conversions, with `places` bits behind the point
inline uint32_t to_int(uint32_t v, int places) {
    const double whole = std::trunc(std::ldexp(value(v), places));
    return whole > 2147483647.0 ? 0x7FFFFFFFu : whole < -2147483648.0 ? 0x80000000u : uint32_t(int32_t(whole));
}
inline uint32_t from_int(uint32_t v, int places) {
    const double exact = std::ldexp(double(int32_t(v)), -places);
    return exact == 0 ? 0 : rounded(std::fabs(exact), exact < 0, false).bits;
}

// ---- the flags of a vector unit
inline uint32_t mac(const Outcome (&lanes)[4], unsigned dest) {
    uint32_t flags = 0;
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned place = 3 - i;
        if (!(dest >> place & 1)) continue;
        const Outcome& r = lanes[i];
        if (r.over) flags |= 1u << (12 + place);
        if (r.under) flags |= 1u << (8 + place);
        if (negative(r.bits)) flags |= 1u << (4 + place);
        if (r.under || (r.bits & 0x7FFFFFFF) == 0) flags |= 1u << place;
    }
    return flags;
}
// Bits 0 to 3 of status, in the order zero, sign, underflow, overflow
inline uint32_t any(uint32_t mac) {
    uint32_t flags = 0;
    for (unsigned kind = 0; kind < 4; ++kind) if (mac >> 4 * kind & 15) flags |= 1u << kind;
    return flags;
}
inline uint32_t status(uint32_t before, uint32_t mac, const Outcome (&lanes)[4], unsigned dest) {
    uint32_t after = (before & 0xFF0) | any(mac) | any(mac) << 6;
    for (unsigned i = 0; i < 4; ++i) if ((dest >> (3 - i) & 1) && lanes[i].lost) after |= 0x100;
    return after;
}

// ---- operands: the ends of the range, small numbers, few bits, exponents that nearly meet
inline constexpr uint32_t kSpecial[] = {0x00000000, 0x80000000, 0x00000001, 0x807FFFFF, 0x00800000, 0x80800001, 0x3F800000, 0xBF800000, 0x3FFFFFFF, 0x3F7FFFFF, 0x40000000, 0x40490FDB, 0x7F7FFFFF, 0x7F800000,
                                        0xFF800001, 0x7FFFFFFF, 0xFFFFFFFF, 0x4EFFFFFF, 0x4F000000, 0xCF000000, 0x01000000, 0x5EADBEEF};
struct Random {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint32_t next() {                                                                         // xorshift64
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return uint32_t(state >> 32);
    }
    uint32_t fraction() {
        const uint32_t v = next();
        switch (next() & 3) {
        case 0: return v & 0x7FFFFF;
        case 1: return v & next() & next() & 0x7FFFFF;
        case 2: return 1u << (v % 23);
        default: return v & 0x7FFFFF & ~0u << (next() % 23);
        }
    }
    uint32_t operand() { return next() % 4 == 0 ? kSpecial[next() % std::size(kSpecial)] : (next() & 0xFF800000u) | fraction(); }
    // The second of a pair: anything, near the first one for sums, or where the product is close to one end of the range
    uint32_t beside(uint32_t a) {
        const int e = power(a);
        int other = 0;
        switch (next() % 5) {
        case 0: return operand();
        case 1: return a ^ (next() & 0x80000003u);
        case 2: other = e + int(next() % 57) - 28; break;
        case 3: other = 127 - e + int(next() % 4); break;
        default: other = 381 - e + int(next() % 4); break;
        }
        return (next() & 0x80000000u) | uint32_t(other < 0 ? 0 : other > 255 ? 255 : other) << 23 | fraction();
    }
};

}  // namespace ee_float_reference
