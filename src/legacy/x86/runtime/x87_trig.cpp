// fsin fcos fsincos fptan.
//
// The processor takes the argument modulo pi / 2 with a pi of 66 bits, and that is part of what a program sees: fsin of the double nearest to pi is
// 1.2246063538223773e-16 and not the 1.2246467991473532e-16 of the mathematicians, and far from 0 the difference grows with the argument. Here the reduction is done
// with the same 66 bits and nothing lost, and sine and cosine of what remains (at most pi / 4) are sums of 13 terms with 128 bits.
//
// Accuracy: the relative error before the last rounding is below 2^-96 (measured over 40,000 arguments of each against 400-bit arithmetic), so that the result is the
// double nearest to the sine of the reduced argument, except when that lies within 2^-43 of a last place from the middle of two doubles: none did. The processor's own
// results have 64 bits and, says its manual, an error below one unit of the last of them: rounded to a double they can differ in about one of 2,000.
#include "x87_number.hpp"

namespace nue::legacy::x86 {
using namespace x87;
namespace {

constexpr u128 kHalfPi = wide(0x3, 0x243F6A8885A308D3);             // pi / 2 of 66 bits, times 2^65

// 1 / (2k + 1)! and 1 / (2k)!, Q1.127.
constexpr u128 kSine[13] = {
    wide(0x8000000000000000, 0x0000000000000000), wide(0x1555555555555555, 0x5555555555555555),
    wide(0x0111111111111111, 0x1111111111111111), wide(0x0006806806806806, 0x8068068068068068),
    wide(0x0000171DE3A556C7, 0x338FAAC1C88E5001), wide(0x00000035CC8ACFEA, 0x89C71FCE8FC97070),
    wide(0x000000005849184E, 0xA1B425F28E0CC749), wide(0x00000000006B9FCF, 0x9CCEE07C476195AC),
    wide(0x000000000000654B, 0x1DC0C2B529AC9814), wide(0x000000000000004B, 0xD26D1A05055C9328),
    wide(0x0000000000000000, 0x2E371DEDB9EAE318), wide(0x0000000000000000, 0x001761B41316381A),
    wide(0x0000000000000000, 0x000009F9E66E8B30),
};
constexpr u128 kCosine[13] = {
    wide(0x8000000000000000, 0x0000000000000000), wide(0x4000000000000000, 0x0000000000000000),
    wide(0x0555555555555555, 0x5555555555555555), wide(0x002D82D82D82D82D, 0x82D82D82D82D82D8),
    wide(0x0000D00D00D00D00, 0xD00D00D00D00D00D), wide(0x0000024FC9F6EF13, 0xEB8E5DE02DA7D4CD),
    wide(0x000000047BB63BFE, 0x3625ED5136A61EB4), wide(0x00000000064E5D2A, 0x301F27482EB7C517),
    wide(0x000000000006B9FC, 0xF9CCEE07C476195B), wide(0x00000000000005A0, 0x9E18EE5F65DEEC01),
    wide(0x0000000000000003, 0xCA8574804044A0F5), wide(0x0000000000000000, 0x0219C72DB6FF0A53),
    wide(0x0000000000000000, 0x0000F96780CB97AC),
};

// |x| = quadrant * pi / 2 + r, with |r| at most pi / 4. r is never 0: the 66 bits of pi / 2 are an odd number.
struct Reduced { unsigned quadrant; bool negative; Wide r; };
Reduced reduce(const Number& x) {
    if (x.exponent < -1) return {0, false, wide_of(x)};              // below 1/2
    u128 rest = u128(x.significand) << (x.exponent + 2);            // in units of 2^-65
    uint64_t quotient = 0;
    for (int k = x.exponent < 62 ? x.exponent + 1 : 62; k >= 0; --k) {
        const u128 part = kHalfPi << k;
        if (rest >= part) { rest -= part; quotient |= 1ull << k; }
    }
    bool negative = false;
    if (rest * 2 > kHalfPi) { rest = kHalfPi - rest; negative = true; ++quotient; }
    return {unsigned(quotient & 3), negative, normal(62, rest)};
}
Wide sine(Wide r) {
    const u128 f = fixed(r, 128);
    return r * normal(0, series(kSine, 13, multiply_high(f, f), true));
}
Wide cosine(Wide r) {
    const u128 f = fixed(r, 128);
    return normal(0, series(kCosine, 13, multiply_high(f, f), true));
}
double round(const X86Context& ctx, bool negative, Wide v) { return to_double(negative, v.exponent, v.significand, direction_of(ctx)); }

// sine: the quadrants are sin r, cos r, -sin r, -cos r; the cosine is one quadrant ahead.
double wave(const X86Context& ctx, const Reduced& x, unsigned ahead, bool negative) {
    const unsigned q = (x.quadrant + ahead) & 3;
    if (q & 1) return round(ctx, bool(q & 2) != negative, cosine(x.r));
    return round(ctx, (bool(q & 2) != negative) != x.negative, sine(x.r));
}
double tangent(const X86Context& ctx, const Reduced& x, bool negative) {
    const Wide s = sine(x.r), c = cosine(x.r);
    if (x.quadrant & 1) return round(ctx, x.negative == negative, c / s);
    return round(ctx, x.negative != negative, s / c);
}

enum class Function { Sine, Cosine, Both, Tangent };
void compute(X86Context& ctx, Function f) {
    const unsigned n = ctx.ftop, next = (n - 1) & 7;
    const bool pushes = f == Function::Both || f == Function::Tangent;
    ctx.fsw = uint16_t(ctx.fsw & ~(X87_C1 | X87_C2));
    if (x87_empty(ctx, 1u << n)) {
        x87_underflow_into(ctx, n);
        if (pushes) x87_push(ctx, default_nan());
        return;
    }
    if (pushes && X86_X87_CHECKS && !(ctx.fempty >> next & 1)) {
        x87_put(ctx, n, default_nan());
        x87_push(ctx, 0);                                                // flags the overflow and pushes the NaN itself
        return;
    }
    const Number x = number(ctx, n);
    double first, second = 1;
    if (x.kind == Number::NaN || x.kind == Number::Infinite) {
        first = second = x.kind == Number::NaN ? x87_nan(ctx, ctx.st[n].d, ctx.st[n].d) : invalid(ctx);
    } else if (x.kind == Number::Zero) {
        first = f == Function::Cosine ? 1 : ctx.st[n].d;
    } else if (x.exponent >= 63) {
        ctx.fsw |= X87_C2;                                               // out of range: nothing changes, and the program reduces the argument itself
        return;
    } else {
        const Reduced r = reduce(x);
        first = f == Function::Tangent ? tangent(ctx, r, x.negative) : f == Function::Cosine ? wave(ctx, r, 1, false) : wave(ctx, r, 0, x.negative);
        if (f == Function::Both) second = wave(ctx, r, 1, false);
    }
    x87_put(ctx, n, first);
    if (pushes) x87_push(ctx, second);                                   // the cosine, or the 1 of fptan
}

}  // namespace

void x87_fsin(X86Context& ctx) { compute(ctx, Function::Sine); }
void x87_fcos(X86Context& ctx) { compute(ctx, Function::Cosine); }
void x87_fsincos(X86Context& ctx) { compute(ctx, Function::Both); }
void x87_fptan(X86Context& ctx) { compute(ctx, Function::Tangent); }

}  // namespace nue::legacy::x86
