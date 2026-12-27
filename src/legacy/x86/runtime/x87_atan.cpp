// fpatan: the angle of the point (st0, st1), in all four quadrants.
//
// The quotient of the smaller and the larger coordinate is brought next to one of 16 tabulated angles with one division; what remains is a sum of 10 terms with 128 bits.
// Angles that contain pi use the 66 bits of it that the processor has.
//
// Accuracy: the relative error before the last rounding is below 2^-103 (measured over 80,000 points against 400-bit arithmetic): the double nearest to the angle.
//
// The answers for zeros, infinities and NaNs follow x87.cpp of x86recomp (https://github.com/Awis13/x86recomp, 1c90fe3a5dad37d0cca551fc9c8ab66a106ede1e, MIT,
// licenses/x86recomp-MIT.txt), which compared them with a processor. So do those of x87_log.cpp, x87_exp.cpp and x87_remainder.cpp.
#include "x87_number.hpp"

namespace nue::legacy::x86 {
using namespace x87;
namespace x87 {
const u128 kOdd[10] = {
    wide(0x8000000000000000, 0x0000000000000000), wide(0x2AAAAAAAAAAAAAAA, 0xAAAAAAAAAAAAAAAB),
    wide(0x1999999999999999, 0x999999999999999A), wide(0x1249249249249249, 0x2492492492492492),
    wide(0x0E38E38E38E38E38, 0xE38E38E38E38E38E), wide(0x0BA2E8BA2E8BA2E8, 0xBA2E8BA2E8BA2E8C),
    wide(0x09D89D89D89D89D8, 0x9D89D89D89D89D8A), wide(0x0888888888888888, 0x8888888888888889),
    wide(0x0787878787878787, 0x8787878787878788), wide(0x06BCA1AF286BCA1A, 0xF286BCA1AF286BCA),
};
}  // namespace x87
namespace {

// Of k / 16, Q2.126.
constexpr u128 kArcTangent[17] = {
    wide(0x0000000000000000, 0x0000000000000000), wide(0x03FEAB76E59FBD38, 0xDB2C9E4B7038B835),
    wide(0x07F56EA6AB0BDB71, 0x9644BCC4F9F44478), wide(0x0BDCBDA5E72D8113, 0x47B0B4F881C9C748),
    wide(0x0FADBAFC96406EB1, 0x56DC79EF5F7A217E), wide(0x1362773707EBCBCD, 0x38B576931A4F5E65),
    wide(0x16F61941E4DEF08E, 0x715464245B9FC890), wide(0x1A64EEC3CC23FCB6, 0xC84F92BD2003CE27),
    wide(0x1DAC670561BB4F68, 0xADFC88BD978751A0), wide(0x20CAFD29B6619F8A, 0x92DA8272D8694570),
    wide(0x23C01757BDFD67E6, 0xD720D78599710DD2), wide(0x268BE0399C6F7688, 0x1089BE388813FCEF),
    wide(0x292F1F464D3DC249, 0x066A1FCA915F6B28), wide(0x2BAB130E2D363020, 0x051C978BCF9481C3),
    wide(0x2E014F8AF08C679C, 0xF2CB69548429110F), wide(0x3033A16E2B149990, 0x227758B11BA4BE89),
    wide(0x3243F6A8885A308D, 0x313198A2E0370734),
};
constexpr u128 kPi = wide(0x3, 0x243F6A8885A308D3) << 62;           // 66 bits, Q2.126

Wide angle(const Number& y, const Number& x) {
    const bool steep = y.exponent > x.exponent || (y.exponent == x.exponent && y.significand > x.significand);
    const Number& large = steep ? y : x;
    const Number& less = steep ? x : y;
    const int apart = less.exponent - large.exponent;                // 0 or below
    const uint64_t high = large.significand >> 32;
    const unsigned k = apart < -6 ? 0 : unsigned((((less.significand >> 32) << 4 >> -apart) + (high >> 1)) / high);
    Wide u;                                                              // of the quotient t: (t - k / 16) / (1 + t k / 16)
    bool minus = false;
    if (k) {
        const u128 w = u128(large.significand) << 10, v = u128(less.significand) << (10 + apart);
        minus = 16 * v < k * w;
        const u128 difference = minus ? k * w - 16 * v : 16 * v - k * w;
        u = difference ? normal(0, difference) / normal(0, 16 * w + k * v) : Wide{0, 0};
    } else {
        u = wide_of(less) / wide_of(large);
    }
    if (u.significand) {
        const u128 f = fixed(u, 128);
        u = u * normal(0, series(kOdd, 10, multiply_high(f, f), true));
    }
    if (!k && !steep && !x.negative) return u;
    const u128 part = fixed(u, 126), t = minus ? kArcTangent[k] - part : kArcTangent[k] + part;
    if (steep) return normal(1, x.negative ? (kPi >> 1) + t : (kPi >> 1) - t);
    return normal(1, x.negative ? kPi - t : t);
}

}  // namespace

void x87_fpatan(X86Context& ctx) {
    const unsigned n0 = ctx.ftop, n1 = x87_index(ctx, 1);
    clear_c1(ctx);
    if (x87_empty(ctx, 1u << n0 | 1u << n1)) {
        x87_underflow_into(ctx, n1);
        return x87_pop(ctx);
    }
    const Number x = number(ctx, n0), y = number(ctx, n1);
    double r;
    if (x.kind == Number::NaN || y.kind == Number::NaN) {
        r = x87_nan(ctx, ctx.st[n0].d, ctx.st[n1].d);
    } else if (y.kind == Number::Infinite && x.kind == Number::Infinite) {
        const Wide v = normal(1, x.negative ? (kPi >> 2) * 3 : kPi >> 2);
        r = to_double(y.negative, v.exponent, v.significand, direction_of(ctx));
    } else if (y.kind == Number::Infinite || (x.kind == Number::Zero && y.kind != Number::Zero)) {
        r = to_double(y.negative, 0, kPi, direction_of(ctx));
    } else if (y.kind == Number::Zero || x.kind == Number::Infinite) {
        r = x.negative ? to_double(y.negative, 1, kPi, direction_of(ctx)) : y.negative ? -0.0 : 0.0;
    } else {
        const Wide v = angle(y, x);
        r = to_double(y.negative, v.exponent, v.significand, direction_of(ctx));
    }
    x87_put(ctx, n1, r);
    x87_pop(ctx);
}

}  // namespace nue::legacy::x86
