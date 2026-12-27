#include "x87_number.hpp"

namespace nue::legacy::x86::x87 {

Number number(double v) {
    const uint64_t bits = std::bit_cast<uint64_t>(v), fraction = bits & 0xFFFFFFFFFFFFFull;
    const int e = int(bits >> 52 & 0x7FF);
    Number n;
    n.negative = bits >> 63;
    if (e == 0x7FF) {
        n.kind = fraction ? Number::NaN : Number::Infinite;
        n.significand = 1ull << 63 | fraction << 11;
    } else if (e) {
        n.kind = Number::Finite;
        n.significand = 1ull << 63 | fraction << 11;
        n.exponent = e - 1023;
    } else if (fraction) {
        const int shift = std::countl_zero(fraction);
        n.kind = Number::Finite;
        n.significand = fraction << shift;
        n.exponent = 63 - shift - 1074;
    }
    return n;
}

Number number(int64_t v) {
    Number n;
    if (!v) return n;
    n.kind = Number::Finite;
    n.negative = v < 0;
    n.significand = n.negative ? 0 - uint64_t(v) : uint64_t(v);
    const int shift = std::countl_zero(n.significand);
    n.significand <<= shift;
    n.exponent = 63 - shift;
    return n;
}

Number number(const X86Context& ctx, unsigned n) { return ctx.fint >> n & 1 ? number(ctx.st[n].i) : number(ctx.st[n].d); }

Number number(const X87Tbyte& v) {
    const int e = v.hi & 0x7FFF;
    Number n;
    n.negative = v.hi >> 15;
    n.significand = v.lo;
    if (e == 0x7FFF || (e && !(v.lo >> 63))) {
        n.kind = v.lo == 1ull << 63 ? Number::Infinite : Number::NaN;
        if (!(v.lo >> 63)) { n.negative = true; n.significand = 0xC000000000000000ull; }
    } else if (v.lo) {
        const int shift = std::countl_zero(v.lo);
        n.kind = Number::Finite;
        n.significand <<= shift;
        n.exponent = (e ? e : 1) - 16383 - shift;
    }
    return n;
}

X87Tbyte tbyte(const Number& v) {
    const unsigned sign = unsigned(v.negative) << 15;
    switch (v.kind) {
    case Number::Zero: return {0, uint16_t(sign)};
    case Number::Finite: return {v.significand, uint16_t(sign | unsigned(v.exponent + 16383))};
    default: return {v.significand, uint16_t(sign | 0x7FFF)};
    }
}

double to_double(bool negative, int exponent, u128 s, unsigned direction) {
    const uint64_t sign = uint64_t(negative) << 63;
    if (!s) return std::bit_cast<double>(sign);
    const bool away = direction == 1 ? negative : direction == 2 && !negative;           // from zero, whatever is left over
    if (exponent > 1023) return std::bit_cast<double>(sign | (direction == 0 || away ? 0x7FF0000000000000ull : 0x7FEFFFFFFFFFFFFFull));
    int drop = 75;
    uint64_t field = 0;
    if (exponent < -1022) drop += -1022 - exponent;
    else field = uint64_t(exponent + 1022);                                                // one less than the exponent: the leading bit of `kept` adds it
    const uint64_t kept = drop > 127 ? 0 : uint64_t(s >> drop);
    const u128 rest = drop > 128 ? 1 : s << (128 - drop), half = u128(1) << 127;          // the rest against the top; far below the last bit any small value will do
    const bool up = direction == 0 ? rest > half || (rest == half && (kept & 1)) : away && rest;
    return std::bit_cast<double>(sign | ((field << 52) + kept + up));
}

double to_double(const Number& v, unsigned direction) {
    const uint64_t sign = uint64_t(v.negative) << 63;
    switch (v.kind) {
    case Number::Zero: return std::bit_cast<double>(sign);
    case Number::Finite: return to_double(v.negative, v.exponent, u128(v.significand) << 64, direction);
    case Number::Infinite: return std::bit_cast<double>(sign | 0x7FF0000000000000ull);
    default: return std::bit_cast<double>(sign | 0x7FF8000000000000ull | (v.significand >> 11 & 0xFFFFFFFFFFFFFull));
    }
}

void put(X86Context& ctx, unsigned n, const Number& v) {
    x87_put(ctx, n, to_double(v, direction_of(ctx)));                   // the processor keeps all 64 bits, and rounds so when they are stored
    if (v.kind != Number::Finite || !(v.significand & 0x7FF) || v.exponent > 62 || v.exponent < 53) return;
    const unsigned below = unsigned(63 - v.exponent);
    if (v.significand & ((1ull << below) - 1)) return;
    const int64_t i = int64_t(v.significand >> below);
    ctx.st[n].i = v.negative ? -i : i;
    ctx.fint = uint8_t(ctx.fint | 1u << n);
}

void push(X86Context& ctx, const Number& v) {
    const bool room = !X86_X87_CHECKS || (ctx.fempty >> ((ctx.ftop - 1u) & 7) & 1);
    x87_push(ctx, 0);
    if (room) put(ctx, ctx.ftop, v);
}

double invalid(X86Context& ctx) {
    x87_flag(ctx, X87_IE);
    return default_nan();
}

// 1 / b by Newton's method from the 32 bits that one division gives: y grows from 32 to 64 to 125 good bits.
Wide operator/(Wide a, Wide b) {
    constexpr u128 kOne = u128(1) << 126;
    const u128 d = b.significand;                                                          // as Q0.128: in [1/2, 1), so that 1 / d is in (1, 2]
    u128 y = u128(~0ull / uint64_t(d >> 96)) << 94;                                       // Q2.126
    for (int step = 0; step < 2; ++step) {
        const u128 t = multiply_high(d, y);
        y = t <= kOne ? y + (multiply_high(y, kOne - t) << 2) : y - (multiply_high(y, t - kOne) << 2);
    }
    const u128 q = multiply_high(a.significand, y);
    if (q >> 126) return {a.exponent - b.exponent, q << 1};
    return {a.exponent - b.exponent - 1, q << 2};
}

u128 series(const u128* c, int count, u128 z, bool alternate) {
    u128 p = c[count - 1];
    for (int k = count - 2; k >= 0; --k) p = alternate ? c[k] - multiply_high(p, z) : c[k] + multiply_high(p, z);
    return p;
}

}  // namespace nue::legacy::x86::x87
