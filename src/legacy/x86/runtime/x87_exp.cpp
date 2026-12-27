// f2xm1: 2 to the power of st0, minus 1.
//
// The argument is split into thirty-seconds, whose powers are a table, and a rest whose power is a sum of 11 terms with 128 bits. Below 1/64 there is no table, and the
// relative accuracy stays.
//
// Accuracy: the relative error before the last rounding is below 2^-100 (measured over 40,000 arguments against 400-bit arithmetic): the nearest double.
#include "x87_number.hpp"

namespace nue::legacy::x86 {
using namespace x87;
namespace {

// 2^(j / 32), Q2.126.
constexpr u128 kPower[32] = {
    wide(0x4000000000000000, 0x0000000000000000), wide(0x4166C34C5615D0EB, 0x9F1523ADA3290600),
    wide(0x42D561B3E6243D8A, 0x62E4ADC610AA60D9), wide(0x444C0740496D4293, 0xAEFC6BB64C633AB1),
    wide(0x45CAE0F1F545EB73, 0x7DF23143AC529E48), wide(0x47521CC5A2E6A9E0, 0x16E00A2643C1EA63),
    wide(0x48E1E9B9D588E19B, 0x07EB6C70572D64EC), wide(0x4A7A77D47F7B84B0, 0x97457D6892A8EF2A),
    wide(0x4C1BF828C6DC54B7, 0xA356918C17217B7B), wide(0x4DC69CDCEAA72A9C, 0x51540BD151E61F90),
    wide(0x4F7A993048D088D6, 0xD0488F84F5DCFEE9), wide(0x513821818624B40C, 0x4DBD0277C067EF54),
    wide(0x52FF6B54D8A89C75, 0x0E5EBFB10B88380E), wide(0x54D0AD5A753E077C, 0x2A0F12761A98FD3A),
    wide(0x56AC1F752150A563, 0x24C054647ACD1762), wide(0x5891FAC0E95612C7, 0xC3E81BF4B690AEC7),
    wide(0x5A827999FCEF3242, 0x2CBEC4D9BAA55F50), wide(0x5C7DD7A3B17DCF74, 0x8DC3CBBC2B35B2D1),
    wide(0x5E8451CFAC061B5F, 0x54408FDB3687D7BD), wide(0x6096266533384A2B, 0x3E22BEACD28043DB),
    wide(0x62B39508AA836D6E, 0x9F156864B26ECF9C), wide(0x64DCDEC3371793D1, 0x4070FC950288B4BF),
    wide(0x6712460A8FC24071, 0xF11AC1C7CAF96377), wide(0x69540EC8F895722D, 0x0912472BE1EF2014),
    wide(0x6BA27E656B4EB57A, 0x1CD345DCC8169FEF), wide(0x6DFDDBCBED791BAA, 0x9EC206AD4F14D532),
    wide(0x70666F76154A7088, 0x832C4A8246E999E5), wide(0x72DC8373BE41A454, 0x0F2F47A5276DD876),
    wide(0x75606373EE921C97, 0x6816BAD9B8372A7D), wide(0x77F25CCDEE6D7AE5, 0xA32B0E7B4A46DC89),
    wide(0x7A92BE8A92436616, 0x3DCE863D76CC07E2), wide(0x7D41D96DB915019D, 0x3E12DD8A18AEBFE6),
};
// 1 / (k + 1)!, Q1.127.
constexpr u128 kGrowth[11] = {
    wide(0x8000000000000000, 0x0000000000000000), wide(0x4000000000000000, 0x0000000000000000),
    wide(0x1555555555555555, 0x5555555555555555), wide(0x0555555555555555, 0x5555555555555555),
    wide(0x0111111111111111, 0x1111111111111111), wide(0x002D82D82D82D82D, 0x82D82D82D82D82D8),
    wide(0x0006806806806806, 0x8068068068068068), wide(0x0000D00D00D00D00, 0xD00D00D00D00D00D),
    wide(0x0000171DE3A556C7, 0x338FAAC1C88E5001), wide(0x0000024FC9F6EF13, 0xEB8E5DE02DA7D4CD),
    wide(0x00000035CC8ACFEA, 0x89C71FCE8FC97070),
};
constexpr Wide kLn2 = {-1, wide(0xB17217F7D1CF79AB, 0xC9E3B39803F2F6B0)};

double power_minus_one(const X86Context& ctx, const Number& x) {        // |x| < 1
    const u128 v = x.exponent < -7 ? 0 : (u128(x.significand) << 64) >> -x.exponent;       // Q1.127
    const int j = int((v + (u128(1) << 121)) >> 122);                                       // thirty-seconds
    const u128 c = u128(unsigned(j)) << 122;
    const bool negative = x.negative != (j && v < c);
    const Wide rest = j ? normal(0, v < c ? c - v : v - c) : wide_of(x);
    Wide e = {0, 0};                                                                         // 2^rest - 1
    if (rest.significand) {
        const Wide g = rest * kLn2;
        e = g * normal(0, series(kGrowth, 11, fixed(g, 128), negative));
    }
    if (!j) return to_double(negative, e.exponent, e.significand, direction_of(ctx));
    const int whole = x.negative ? -j : j, step = whole & 31, power = (whole - step) / 32;  // -1, 0 or 1
    const u128 p = power > 0 ? kPower[step] << 1 : kPower[step] >> -power;
    const u128 change = multiply_high(p, fixed(e, 127)) << 1;
    const u128 sum = p - (u128(1) << 126) + (negative ? 0 - change : change);               // from -1/2 to 1, with its sign in the top bit
    const bool below = sum >> 127;
    const Wide r = normal(1, below ? 0 - sum : sum);
    return to_double(below, r.exponent, r.significand, direction_of(ctx));
}

}  // namespace

void x87_f2xm1(X86Context& ctx) {
    const unsigned n = ctx.ftop;
    clear_c1(ctx);
    if (x87_empty(ctx, 1u << n)) return x87_underflow_into(ctx, n);
    const Number x = number(ctx, n);
    double r = ctx.st[n].d;                                               // zeros, plus infinity, and what is outside of [-1, 1]: not defined, the processors that were asked leave it
    if (x.kind == Number::NaN) r = x87_nan(ctx, r, r);
    else if (x.kind == Number::Infinite && x.negative) r = -1;
    else if (x.kind == Number::Finite && x.exponent < 0) r = power_minus_one(ctx, x);
    else if (r == -1) r = -0.5;                                           // and 1 gives 1
    x87_put(ctx, n, r);
}

}  // namespace nue::legacy::x86
