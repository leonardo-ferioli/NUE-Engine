// What x87.h leaves out of line: faults of the stack and of operands, integers that travel beside their value, and rounding that the host cannot do by itself:
// another direction than nearest, or 24 bits from operands that have more.
#include "x87_number.hpp"

namespace nue::legacy::x86 {
using namespace x87;

// ---- flags and faults

void x87_summary(X86Context& ctx) {
    const bool unmasked = ctx.fsw & ~ctx.fcw & X87_EXCEPTIONS;
    ctx.fsw = uint16_t((ctx.fsw & ~(X87_ES | X87_BUSY)) | (unmasked ? X87_ES | X87_BUSY : 0));
}
void x87_flag(X86Context& ctx, unsigned flags) {
    ctx.fsw = uint16_t(ctx.fsw | flags);
    x87_summary(ctx);
}
void x87_underflow(X86Context& ctx) {
    ctx.fsw = uint16_t(ctx.fsw & ~X87_C1);
    x87_flag(ctx, X87_IE | X87_SF);
}
void x87_underflow_into(X86Context& ctx, unsigned n) {
    x87_underflow(ctx);
    ctx.fempty = uint8_t(ctx.fempty & ~(1u << n));
    x87_put(ctx, n, default_nan());
}
double x87_overflow(X86Context& ctx) {
    x87_flag(ctx, X87_IE | X87_SF | X87_C1);
    return default_nan();
}
void x87_fxch_empty(X86Context& ctx, unsigned a, unsigned b) {
    x87_underflow(ctx);
    const double va = ctx.fempty >> a & 1 ? default_nan() : ctx.st[a].d, vb = ctx.fempty >> b & 1 ? default_nan() : ctx.st[b].d;
    ctx.fempty = uint8_t(ctx.fempty & ~(1u << a | 1u << b));
    x87_put(ctx, a, vb);
    x87_put(ctx, b, va);
}

// Of two NaNs the one with the larger significand, and of two alike the positive one. The result is quiet. The processor's rule: the host's own would depend on the host.
double x87_nan(X86Context& ctx, double a, double b) {
    constexpr uint64_t kQuiet = 1ull << 51, kFraction = (1ull << 52) - 1;
    const uint64_t x = std::bit_cast<uint64_t>(a), y = std::bit_cast<uint64_t>(b);
    const bool nan_a = a != a, nan_b = b != b;
    if (!nan_a && !nan_b) return invalid(ctx);
    if ((nan_a && !(x & kQuiet)) || (nan_b && !(y & kQuiet))) x87_flag(ctx, X87_IE);
    uint64_t r = nan_a ? x : y;
    if (nan_a && nan_b) r = (x & kFraction) != (y & kFraction) ? ((x & kFraction) > (y & kFraction) ? x : y) : x >> 63 ? y : x;
    return std::bit_cast<double>(r | kQuiet);
}
double x87_quiet(X86Context& ctx, double v) { return x87_nan(ctx, v, v); }
double x87_wide_nan(uint32_t bits) { return std::bit_cast<double>(uint64_t(bits >> 31) << 63 | 0x7FF0000000000000ull | uint64_t(bits & 0x7FFFFF) << 29); }
double x87_divide_by_zero(X86Context& ctx, double a, double b) {
    if (a != a || a == 0) return x87_nan(ctx, a, b);
    const uint64_t sign = (std::bit_cast<uint64_t>(a) ^ std::bit_cast<uint64_t>(b)) & 1ull << 63;
    if (__builtin_isfinite(a)) x87_flag(ctx, X87_ZE);
    return std::bit_cast<double>(sign | 0x7FF0000000000000ull);
}

// The codes of the exception record. Of several unmasked flags the lowest speaks.
void x87_unmasked(X86Context& ctx, uint32_t address) {
    const unsigned pending = ctx.fsw & ~ctx.fcw & X87_EXCEPTIONS;
    static constexpr uint32_t kCodes[6] = {0xC0000090, 0xC000008D, 0xC000008E, 0xC0000091, 0xC0000093, 0xC000008F};     // invalid, denormal, division, overflow, underflow, inexact
    if (!pending) return;
    const uint32_t code = (pending & X87_IE) && (ctx.fsw & X87_SF) ? 0xC0000092 : kCodes[std::countr_zero(pending)];      // 0xC0000092: the stack
    ctx.machine->raise(ctx, address, code);
}

// ---- integers of 64 bits that a double cannot hold

void x87_copy_integer(X86Context& ctx, unsigned to, unsigned from) {
    // An overflow of the stack has put a NaN there: then `d` is another value and the integer does not go with it.
    const bool goes = (ctx.fint >> from & 1) && std::bit_cast<uint64_t>(ctx.st[to].d) == std::bit_cast<uint64_t>(ctx.st[from].d);
    if (goes) ctx.st[to].i = ctx.st[from].i;
    ctx.fint = uint8_t((ctx.fint & ~(1u << to)) | unsigned(goes) << to);
}
void x87_swap_integer(X86Context& ctx, unsigned a, unsigned b) {
    const int64_t i = ctx.st[a].i;
    ctx.st[a].i = ctx.st[b].i;
    ctx.st[b].i = i;
    const unsigned differ = (ctx.fint >> a ^ ctx.fint >> b) & 1;
    ctx.fint = uint8_t(ctx.fint ^ (a == b ? 0 : differ << a | differ << b));
}
void x87_negate_integer(X86Context& ctx, unsigned n) {
    if (!(ctx.fint >> n & 1)) return;
    // 0 becomes -0 and -2^63 becomes 2^63: the double says it, an integer does not.
    if (ctx.st[n].i == 0 || ctx.st[n].i == std::numeric_limits<int64_t>::min()) ctx.fint = uint8_t(ctx.fint & ~(1u << n));
    else ctx.st[n].i = -ctx.st[n].i;
}
void x87_absolute_integer(X86Context& ctx, unsigned n) {
    if ((ctx.fint >> n & 1) && ctx.st[n].i < 0) x87_negate_integer(ctx, n);
}

// ---- rounding

double x87_round_integer(double v, unsigned direction) {
    if (!(__builtin_fabs(v) < 0x1p52)) return v;                       // an integer already, infinity or NaN
    double r = __builtin_floor(v);
    if (direction == 2) r = __builtin_ceil(v);
    else if (direction == 3) r = __builtin_trunc(v);
    else if (direction == 0) {
        const double above = v - r;                                         // exact
        if (above > 0.5 || (above == 0.5 && __builtin_trunc(r * 0.5) != r * 0.5)) r += 1;
    }
    return __builtin_copysign(r, v);
}

float x87_round_float(double v, unsigned direction) {
    const uint64_t bits = std::bit_cast<uint64_t>(v), fraction = bits & 0xFFFFFFFFFFFFFull;
    const uint32_t sign = uint32_t(bits >> 63) << 31;
    const int e = int(bits >> 52 & 0x7FF);
    if (e == 0x7FF) return std::bit_cast<float>(sign | 0x7F800000u | (fraction ? 0x400000u | uint32_t(fraction >> 29) : 0));
    if (!(bits << 1)) return std::bit_cast<float>(sign);
    const bool away = direction == 1 ? sign != 0 : direction == 2 && !sign;
    if (e > 1023 + 127) return std::bit_cast<float>(sign | (direction == 0 || away ? 0x7F800000u : 0x7F7FFFFFu));
    int drop = 29;
    uint32_t field = 0;
    if (e < 1023 - 126) drop += 1023 - 126 - e;
    else field = uint32_t(e - (1023 - 126));                             // one less than the exponent: the leading bit adds it
    if (drop > 62) drop = 62;                                            // nothing is left but the direction
    const uint64_t s = (e ? 1ull << 52 : 0) | fraction, rest = s & ((1ull << drop) - 1), half = 1ull << (drop - 1);
    uint32_t kept = uint32_t(s >> drop);
    if (direction == 0 ? rest > half || (rest == half && (kept & 1)) : away && rest) ++kept;
    return std::bit_cast<float>(sign | ((field << 23) + kept));
}

namespace {

// The host as it is by default, while something is computed on it. keep() ties a value to its place: without it the compiler may move the arithmetic to the other side of
// the change of mode, which it knows nothing about.
class Host {
public:
    explicit Host(const X86Context& ctx) : mxcsr_(ctx.mxcsr) { if (mxcsr_ & 0xE000) x86_host_float(0x1F80); }
    ~Host() { if (mxcsr_ & 0xE000) x86_host_float(mxcsr_); }
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;
    static void keep(double& v) { __asm__ __volatile__("" : "+m"(v)); }

private:
    uint32_t mxcsr_;
};

// a * b - p exactly, p being the product rounded (Dekker). Factors between 1 and 4: nothing overflows.
double product_error(double a, double b, double p) {
    constexpr double kSplit = 0x1p27 + 1;
    const double ca = kSplit * a, cb = kSplit * b, ah = ca - (ca - a), bh = cb - (cb - b), al = a - ah, bl = b - bh;
    return ((ah * bh - p) + ah * bl + al * bh) + al * bl;
}

// `r` is a result rounded to nearest, and `error` has the sign of what it lacks: the exact result is r + error. Rounds the exact result to `bits` bits.
double round_again(double r, double error, unsigned bits, unsigned direction) {
    const uint64_t all = std::bit_cast<uint64_t>(r), sign = all & 1ull << 63, magnitude = all & ~(1ull << 63), unit = 1ull << (53 - bits), rest = magnitude & (unit - 1);
    const int more = error == 0 ? 0 : (error > 0) == !sign ? 1 : -1;   // the exact magnitude against r's
    uint64_t lower = magnitude - rest;                                      // the neighbour below, or the exact result itself
    int place = 0;                                                          // how far the exact result is above it: 0 not at all, 1 less than half, 2 half, 3 more
    if (bits == 53) {
        if (more < 0) { lower -= 1; place = 3; }                          // r was rounded up to it
        else if (more > 0) place = 1;
        if (direction == 0) return r;
    } else if (rest == 0) {
        if (more < 0) { lower -= unit; place = 3; }
        else if (more > 0) place = 1;
    } else {
        const uint64_t half = unit >> 1;
        place = rest < half ? 1 : rest > half ? 3 : 2 + more;
    }
    const bool up = direction == 0 ? place == 3 || (place == 2 && (lower & unit)) : direction == 1 ? sign && place : direction == 2 ? !sign && place : false;
    return std::bit_cast<double>(sign | (lower + (up ? unit : 0)));
}
double significand_of(const Number& n) { return std::bit_cast<double>(0x3FF0000000000000ull | (n.significand >> 11 & 0xFFFFFFFFFFFFFull)); }      // in [1, 2)
double scaled(double v, int exponent, bool negative) {
    Number n = number(v);
    n.exponent += exponent;
    n.negative = negative;
    return to_double(n);
}
}  // namespace

double x87_exact(X86Context& ctx, X87Op op, double a, double b) {
    const unsigned direction = direction_of(ctx), bits = (ctx.fcw & 0x300) == 0 ? 24 : 53;
    if (op == X87_SUBR || op == X87_DIVR) { const double t = a; a = b; b = t; op = op == X87_SUBR ? X87_SUB : X87_DIV; }
    if (op == X87_SUB) { b = -b; op = X87_ADD; }
    const Number x = number(a), y = number(b);
    if (x.kind == Number::Infinite || y.kind == Number::Infinite || (op != X87_ADD && (x.kind == Number::Zero || y.kind == Number::Zero))) {      // exact, and not a NaN: the caller looked
        switch (op) {
        case X87_ADD: return a + b;
        case X87_MUL: return a * b;
        case X87_DIV: return a / b;
        default: return a;                                                 // the square root of 0 and of infinity
        }
    }
    const Host host(ctx);
    if (op == X87_ADD) {
        Host::keep(a);
        Host::keep(b);
        double r = a + b;
        const double t = r - a;
        double error = (a - (r - t)) + (b - t);                            // exact (Knuth)
        Host::keep(r);
        Host::keep(error);
        if (r == 0) return std::bit_cast<double>(std::bit_cast<uint64_t>(a) >> 63 == std::bit_cast<uint64_t>(b) >> 63 ? std::bit_cast<uint64_t>(a) : direction == 1 ? 1ull << 63 : 0);
        if (__builtin_isinf(r)) return r;
        return round_again(r, error, bits, direction);
    }
    double m = significand_of(x), n = significand_of(y), r, error;
    int exponent = x.exponent;
    if (op == X87_SQRT && (exponent & 1)) { m *= 2; --exponent; }
    Host::keep(m);
    Host::keep(n);
    if (op == X87_MUL) {
        exponent += y.exponent;
        r = m * n;
        error = product_error(m, n, r);
    } else if (op == X87_DIV) {
        exponent -= y.exponent;
        r = m / n;
        const double p = r * n;
        error = (m - p) - product_error(r, n, p);                          // the remainder: its sign is that of the error, for n is positive
    } else {
        exponent /= 2;
        r = __builtin_sqrt(m);
        const double p = r * r;
        error = (m - p) - product_error(r, r, p);
    }
    Host::keep(r);
    Host::keep(error);
    // The signs come last, so the direction is turned for a negative result.
    const bool negative = op != X87_SQRT && x.negative != y.negative;
    const unsigned turned = negative && (direction == 1 || direction == 2) ? 3 - direction : direction;
    return scaled(round_again(r, error, bits, turned), exponent, negative);
}

}  // namespace nue::legacy::x86
