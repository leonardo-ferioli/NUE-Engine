// fprem fprem1 fscale fxtract: exact, on the significands. An integer that `fild qword` brought is taken with its 64 bits.
#include "x87_number.hpp"

namespace nue::legacy::x86 {
using namespace x87;
namespace {

// value = v / 2^63 * 2^exponent, v not normalised
Number finite(bool negative, uint64_t v, int exponent) {
    Number n;
    n.negative = negative;
    if (!v) return n;
    const int shift = std::countl_zero(v);
    n.kind = Number::Finite;
    n.exponent = exponent - shift;
    n.significand = v << shift;
    return n;
}
// One step of a long division: takes the next bit down (a 0) and subtracts if it can.
bool step(uint64_t& rest, uint64_t divisor) {
    const bool carry = rest >> 63;
    rest <<= 1;
    if (!carry && rest < divisor) return false;
    rest -= divisor;
    return true;
}

// The quotient is cut off (fprem) or the nearest, the even one of two (fprem1). C0 C3 C1 get its last three bits. When the exponents are 64 or more apart the processor
// reduces the dividend by 32 to 63 bits and sets C2, and the program comes back.
void remainder(X86Context& ctx, bool nearest) {
    const unsigned n0 = ctx.ftop, n1 = x87_index(ctx, 1);
    ctx.fsw = uint16_t(ctx.fsw & ~(X87_C1 | X87_C2));
    if (x87_empty(ctx, 1u << n0 | 1u << n1)) return x87_underflow_into(ctx, n0);
    const Number a = number(ctx, n0), b = number(ctx, n1);
    if (a.kind == Number::NaN || b.kind == Number::NaN) return x87_put(ctx, n0, x87_nan(ctx, ctx.st[n0].d, ctx.st[n1].d));
    if (a.kind == Number::Infinite || b.kind == Number::Zero) return x87_put(ctx, n0, invalid(ctx));
    uint64_t quotient = 0;
    if (a.kind == Number::Finite && b.kind == Number::Finite) {
        const int apart = a.exponent - b.exponent;
        uint64_t rest = a.significand;
        if (apart >= 64) {
            const int count = (apart & 31) | 32;
            if (rest >= b.significand) rest -= b.significand;
            for (int k = 0; k < count; ++k) step(rest, b.significand);
            put(ctx, n0, finite(a.negative, rest, a.exponent - count));
            return x87_set_cc(ctx, X87_C2);
        }
        if (apart >= 0) {
            if (rest >= b.significand) { rest -= b.significand; quotient = 1; }
            for (int k = 0; k < apart; ++k) quotient = quotient << 1 | uint64_t(step(rest, b.significand));
            bool negative = a.negative;
            const uint64_t other = b.significand - rest;
            if (nearest && (rest > other || (rest == other && (quotient & 1)))) { rest = other; negative = !negative; ++quotient; }
            put(ctx, n0, finite(rest ? negative : a.negative, rest, b.exponent));
        } else if (nearest && apart == -1 && a.significand > b.significand) {     // between a half and one: the nearest quotient is 1
            put(ctx, n0, finite(!a.negative, b.significand - (a.significand - b.significand), a.exponent));
            quotient = 1;
        }
    }
    x87_set_cc(ctx, (quotient & 4 ? X87_C0 : 0) | (quotient & 2 ? X87_C3 : 0) | (quotient & 1 ? X87_C1 : 0));
}

}  // namespace

void x87_fprem(X86Context& ctx) { remainder(ctx, false); }
void x87_fprem1(X86Context& ctx) { remainder(ctx, true); }

// st0 times 2 to the power of st1, cut off to an integer.
void x87_fscale(X86Context& ctx) {
    const unsigned n0 = ctx.ftop, n1 = x87_index(ctx, 1);
    clear_c1(ctx);
    if (x87_empty(ctx, 1u << n0 | 1u << n1)) return x87_underflow_into(ctx, n0);
    const Number a = number(ctx, n0), b = number(ctx, n1);
    if (a.kind == Number::NaN || b.kind == Number::NaN) return x87_put(ctx, n0, x87_nan(ctx, ctx.st[n0].d, ctx.st[n1].d));
    if (b.kind == Number::Infinite) {
        Number r;
        r.negative = a.negative;
        if (b.negative) {
            if (a.kind == Number::Infinite) return x87_put(ctx, n0, invalid(ctx));
        } else {
            if (a.kind == Number::Zero) return x87_put(ctx, n0, invalid(ctx));
            r.kind = Number::Infinite;
        }
        return x87_put(ctx, n0, to_double(r));
    }
    if (a.kind != Number::Finite || b.kind == Number::Zero || b.exponent < 0) return;
    const int by = b.exponent >= 16 ? 0x10000 : int(b.significand >> (63 - b.exponent));
    x87_put(ctx, n0, to_double(a.negative, a.exponent + (b.negative ? -by : by), u128(a.significand) << 64, direction_of(ctx)));
}

// st0 becomes the exponent, and the significand, with the sign, is pushed.
void x87_fxtract(X86Context& ctx) {
    const unsigned n = ctx.ftop;
    clear_c1(ctx);
    if (x87_empty(ctx, 1u << n) || (X86_X87_CHECKS && !(ctx.fempty >> ((n - 1) & 7) & 1))) {
        if (x87_empty(ctx, 1u << n)) x87_underflow_into(ctx, n);
        else x87_put(ctx, n, default_nan());
        return x87_push(ctx, default_nan());                               // flags the overflow, if it is one
    }
    const Number a = number(ctx, n);
    double exponent, significand = ctx.st[n].d;
    switch (a.kind) {
    case Number::NaN: exponent = significand = x87_nan(ctx, significand, significand); break;
    case Number::Infinite: exponent = std::numeric_limits<double>::infinity(); break;
    case Number::Zero:
        x87_flag(ctx, X87_ZE);
        exponent = -std::numeric_limits<double>::infinity();
        break;
    default:
        exponent = a.exponent;
        significand = to_double(a.negative, 0, u128(a.significand) << 64, 3);      // cut off, so that an integer of 64 bits does not become 2
        break;
    }
    x87_put(ctx, n, exponent);
    x87_push(ctx, significand);
}

}  // namespace nue::legacy::x86
