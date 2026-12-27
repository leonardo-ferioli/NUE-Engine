// fyl2x and fyl2xp1: st1 times the logarithm of st0, or of st0 + 1, to the base 2.
//
// The argument is brought into [sqrt(1/2), sqrt(2)] and divided by the nearest of 47 sixty-fourths, whose logarithms are a table; what remains is an inverse hyperbolic
// tangent of 7 terms with 128 bits. Next to 1, and for a small argument of fyl2xp1, no table comes in and the relative accuracy stays.
//
// Accuracy: the relative error before the last rounding is below 2^-104 (measured over 40,000 arguments of each against 400-bit arithmetic): the double nearest to the
// product. A power of two gives an exact logarithm.
#include "x87_number.hpp"

namespace nue::legacy::x86 {
using namespace x87;
namespace {

// Of |log2(k / 64)|, k = 45 to 91, Q16.112. The first 19 are negative.
constexpr u128 kLog2[47] = {
    wide(0x00008215EA5CD3E4, 0xC4C79B39FFEEBC29), wide(0x000079F7D7F94E2A, 0xCD3BED456B24ED11),
    wide(0x00007206770B517F, 0x90E25762B11993C9), wide(0x00006A3FE5C60429, 0x78605FF4EDF5F974),
    wide(0x000062A2602AFEF4, 0xC999AA6DF8B7D835), wide(0x00005B2C3DA19723, 0xA80DB6A048059281),
    wide(0x000053DBEECB3B16, 0x61E393A16B94B51D), wide(0x00004CAFFB8DC3B9, 0xA1968925E378D67D),
    wide(0x000045A7014D8FC5, 0x61C8D43E017579B7), wide(0x00003EBFB1520C7C, 0x69211FDEC9E1EC5D),
    wide(0x000037F8CF4FFFE9, 0x980DE057BDC173EC), wide(0x0000315130157F7A, 0x64CCD536FC5BEC1A),
    wide(0x00002AC7B853FF59, 0x64190E41BCA6EF96), wide(0x0000245B5B855669, 0x2DA5A475E64E39C9),
    wide(0x00001E0B1AE8F2FD, 0x5664B3A58DB2427E), wide(0x000017D60496CFBB, 0x4C673B4511F8C2B5),
    wide(0x000011BB32A60054, 0x9D0CC62A295DE73A), wide(0x00000BB9CA64ECAC, 0x6AAEF2E1C07F0439),
    wide(0x000005D0FBA187CD, 0x558D9520D847DF03), wide(0x0000000000000000, 0x0000000000000000),
    wide(0x000005B9E5A170B4, 0x8A629B89F8846043), wide(0x00000B5D69BAC77E, 0xC3989B03784B5BE1),
    wide(0x000010EB389FA29F, 0x9AB3CF74BAB99921), wide(0x00001663F6FAC913, 0x167CCC5382614457),
    wide(0x00001BC84240ADAB, 0xBA63B2C5A6E5197B), wide(0x00002118B119B4F3, 0xC72C4F78DFA14AA5),
    wide(0x00002655D3C4F15C, 0x343EA3E580EB4E97), wide(0x00002B803473F7AD, 0x0F3F401624140D17),
    wide(0x0000309857A05E07, 0x65FBA4491DCEC753), wide(0x0000359EBC5B69D9, 0x27DFC23D9780306C),
    wide(0x00003A93DC9864B2, 0xDF91E96ACA04740B), wide(0x00003F782D7204D0, 0x144751B3314F09DE),
    wide(0x0000444C1F6B4C2D, 0xD72C25C169E5693A), wide(0x000049101EAC381C, 0xE60916E52E91300F),
    wide(0x00004DC4933A9337, 0xB36644CDB2581FB9), wide(0x00005269E12F346E, 0x2BF924AFDBFD36BF),
    wide(0x0000570068E7EF5A, 0x1E7E802C48281A2F), wide(0x00005B8887367433, 0x795E35482D13DC0F),
    wide(0x00006002958C5871, 0x50CABAD827D37DEB), wide(0x0000646EEA247C5C, 0x22D2CAD415AE1A71),
    wide(0x000068CDD829FD81, 0x4275F1035E5E7B17), wide(0x00006D1FAFDCE20A, 0x829051BBE3F6289E),
    wide(0x00007164BEB4A56D, 0x59F9FB952BBBCCC3), wide(0x0000759D4F80CBA8, 0x3BF8FAF866415555),
    wide(0x000079C9AA879D53, 0x483146784BD1C44D), wide(0x00007DEA15A32C1B, 0x3B3864C6001143D7),
    wide(0x000081FED45CBCCB, 0xF99CA1A3202B3D69),
};
constexpr Wide kTwoLog2E = {1, wide(0xB8AA3B295C17F0BB, 0xBE87FED0691D3E89)};
constexpr u128 kSqrt2 = wide(0x5A827999FCEF3242, 0x2CBEC4D9BAA55F50);                                       // Q2.126

// 2 atanh(u) / ln 2
Wide two_atanh(Wide u) {
    const u128 f = fixed(u, 128);
    return u * normal(0, series(kOdd, 7, multiply_high(f, f), false)) * kTwoLog2E;
}
struct Signed { bool negative; Wide v; };

// log2 of m * 2^exponent, with m in [1, 2) as Q2.126 and its lowest bit 0.
Signed log2_of(u128 m, int exponent) {
    if (m > kSqrt2) { m >>= 1; ++exponent; }
    const unsigned k = unsigned((m + (u128(1) << 119)) >> 120);      // m in sixty-fourths
    const u128 c = u128(k) << 120;
    const bool below = m < c;
    const Wide t = m == c ? Wide{0, 0} : two_atanh(normal(0, below ? c - m : m - c) / normal(0, m + c));
    if (exponent == 0 && k == 64) return {below, t};
    // Whole numbers up to 1,100 and 112 bits behind the point. The sum is never small: its parts would have to cancel, and they were chosen so that they do not.
    __int128 sum = __int128(exponent) * (__int128(1) << 112) + (k < 64 ? -__int128(kLog2[k - 45]) : __int128(kLog2[k - 45]));
    sum += below ? -__int128(fixed(t, 112)) : __int128(fixed(t, 112));
    return {sum < 0, normal(15, u128(sum < 0 ? -sum : sum))};
}
Signed log2_of_one_plus(const Number& x) {                             // above -1
    if (x.exponent < -7) {                                                // 2 atanh(x / (2 + x))
        const u128 two = u128(1) << 127, part = -x.exponent > 126 ? 0 : (u128(x.significand) << 64) >> (1 - x.exponent);
        return {x.negative, two_atanh(wide_of(x) / normal(1, x.negative ? two - part : two + part))};
    }
    if (x.exponent > 0) {                                                 // 1 + x with whatever of the 1 falls into 126 bits
        const u128 part = x.exponent > 125 ? 0 : (u128(1) << 126) >> x.exponent, sum = (u128(x.significand) << 63) + part;
        return sum >> 127 ? log2_of(sum >> 1, x.exponent + 1) : log2_of(sum, x.exponent);
    }
    const u128 one = u128(1) << 126, part = (u128(x.significand) << 63) >> -x.exponent, sum = x.negative ? one - part : one + part;
    if (sum >> 127) return log2_of(sum >> 1, 1);
    const int shift = leading_zeros(sum) - 1;
    return log2_of(sum << shift, -shift);
}

double product(const X86Context& ctx, const Number& y, const Signed& l) {
    const Wide v = wide_of(y) * l.v;
    return to_double(y.negative != l.negative, v.exponent, v.significand, direction_of(ctx));
}
double infinity(bool negative) { return negative ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity(); }
double zero(bool negative) { return negative ? -0.0 : 0.0; }

double y_log2_x(X86Context& ctx, const Number& x, const Number& y) {
    const bool one = x.kind == Number::Finite && x.exponent == 0 && x.significand == 1ull << 63;
    const bool falls = x.kind == Number::Zero || (x.kind == Number::Finite && x.exponent < 0);       // the logarithm is negative
    if (x.negative && x.kind != Number::Zero) return invalid(ctx);
    if (x.kind == Number::Infinite) return y.kind == Number::Zero ? invalid(ctx) : infinity(y.negative);
    if (y.kind == Number::Infinite) return one ? invalid(ctx) : infinity(y.negative != falls);
    if (x.kind == Number::Zero) {
        if (y.kind == Number::Zero) return invalid(ctx);
        x87_flag(ctx, X87_ZE);
        return infinity(!y.negative);
    }
    if (y.kind == Number::Zero || one) return zero(y.negative != falls);
    return product(ctx, y, log2_of(u128(x.significand) << 63, x.exponent));
}
double y_log2_x_plus_1(X86Context& ctx, const Number& x, const Number& y) {
    if (x.kind == Number::Infinite) return x.negative || y.kind == Number::Zero ? invalid(ctx) : infinity(y.negative);
    if (y.kind == Number::Infinite) return x.kind == Number::Zero ? invalid(ctx) : infinity(x.negative != y.negative);
    if (x.kind == Number::Zero || y.kind == Number::Zero) return zero(x.negative != y.negative);
    if (x.negative && x.exponent >= 0) return to_double(x);               // -1 and below: not defined; the processors that were asked leave st0
    return product(ctx, y, log2_of_one_plus(x));
}

template <double (*F)(X86Context&, const Number&, const Number&)> void compute(X86Context& ctx) {
    const unsigned n0 = ctx.ftop, n1 = x87_index(ctx, 1);
    clear_c1(ctx);
    if (x87_empty(ctx, 1u << n0 | 1u << n1)) {
        x87_underflow_into(ctx, n1);
        return x87_pop(ctx);
    }
    const Number x = number(ctx, n0), y = number(ctx, n1);
    x87_put(ctx, n1, x.kind == Number::NaN || y.kind == Number::NaN ? x87_nan(ctx, ctx.st[n0].d, ctx.st[n1].d) : F(ctx, x, y));
    x87_pop(ctx);
}

}  // namespace

void x87_fyl2x(X86Context& ctx) { compute<y_log2_x>(ctx); }
void x87_fyl2xp1(X86Context& ctx) { compute<y_log2_x_plus_1>(ctx); }

}  // namespace nue::legacy::x86
