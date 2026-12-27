// What the long x87 functions compute with: a register taken apart, and numbers with 128 bits of significand. Integers only: the results are the same on every host
// and under every rounding mode of it.
#pragma once
#include "nue_legacy/x86/x87.h"

namespace nue::legacy::x86::x87 {

using u128 = unsigned __int128;                                     // clang has it for every 64-bit host. Its division is a library call, which Windows has not: not used
constexpr u128 wide(uint64_t high, uint64_t low) { return u128(high) << 64 | low; }

inline constexpr uint64_t kDefaultNaN = 0xFFF8000000000000ull;      // the result of an invalid operation
inline double default_nan() { return std::bit_cast<double>(kDefaultNaN); }

struct Number {
    enum Kind : uint8_t { Zero, Finite, Infinite, NaN } kind = Zero;
    bool negative = false;
    int exponent = 0;                                                  // Finite: the value is significand / 2^63 * 2^exponent
    uint64_t significand = 0;                                          // as in the 80-bit format: bit 63 is set, except in a zero
};

Number number(double v);
Number number(int64_t v);
Number number(const X86Context& ctx, unsigned n);                   // st[n], with all the bits of an integer that `fild qword` left there
Number number(const X87Tbyte& v);                                   // an encoding the processor does not take (no integer bit) is a NaN
X87Tbyte tbyte(const Number& v);

// Rounds to a double. The value is significand / 2^127 * 2^exponent, with bit 127 set, or 0. `direction` is the rounding field: 0 nearest, 1 down, 2 up, 3 to zero.
double to_double(bool negative, int exponent, u128 significand, unsigned direction);
double to_double(const Number& v);                                  // to nearest

void put(X86Context& ctx, unsigned n, const Number& v);             // st[n], which is not empty. A 64-bit integer keeps its bits
void push(X86Context& ctx, const Number& v);
double invalid(X86Context& ctx);                                    // flags an invalid operation; the default NaN

inline unsigned direction_of(const X86Context& ctx) { return ctx.fcw >> 10 & 3; }
inline void clear_c1(X86Context& ctx) { ctx.fsw = uint16_t(ctx.fsw & ~X87_C1); }

// The upper half of a 256-bit product.
inline u128 multiply_high(u128 a, u128 b) {
    const uint64_t ah = uint64_t(a >> 64), al = uint64_t(a), bh = uint64_t(b >> 64), bl = uint64_t(b);
    const u128 low = u128(al) * bl, one = u128(al) * bh, two = u128(ah) * bl;
    const u128 middle = (low >> 64) + uint64_t(one) + uint64_t(two);
    return u128(ah) * bh + (one >> 64) + (two >> 64) + (middle >> 64);
}
inline int leading_zeros(u128 v) { return v >> 64 ? std::countl_zero(uint64_t(v >> 64)) : 64 + std::countl_zero(uint64_t(v)); }

// A positive number: significand / 2^127 * 2^exponent, bit 127 set, or 0 as {0, 0}.
struct Wide { int exponent; u128 significand; };
inline Wide normal(int exponent, u128 v) {
    if (!v) return {0, 0};
    const int n = leading_zeros(v);
    return {exponent - n, v << n};
}
inline Wide wide_of(const Number& v) { return {v.exponent, u128(v.significand) << 64}; }
inline Wide operator*(Wide a, Wide b) {
    const u128 p = multiply_high(a.significand, b.significand);
    if (p >> 127) return {a.exponent + b.exponent + 1, p};
    return {a.exponent + b.exponent, p << 1};
}
Wide operator/(Wide a, Wide b);                                     // neither is 0; the error is below 2^-118
// With `bits` bits after the point, cut off. The value must fit.
inline u128 fixed(Wide v, int bits) {
    const int down = 127 - bits - v.exponent;
    return !v.significand || down > 127 ? 0 : v.significand >> down;
}
// c[0] + c[1] z + c[2] z^2 ..., or with alternating signs: c in Q1.127, z in Q0.128, the result in Q1.127.
u128 series(const u128* c, int count, u128 z, bool alternate);

extern const u128 kOdd[10];                                         // 1 / (2k + 1), Q1.127: arc tangent and hyperbolic arc tangent (x87_atan.cpp)

}  // namespace nue::legacy::x86::x87
