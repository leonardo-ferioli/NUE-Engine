// Values of ten bytes in memory: the 80-bit format (fld and fstp tbyte) and 18 decimal digits (fbld, fbstp).
//
// What the unit wrote itself comes back as it was: a double, or an integer of 64 bits. Of an 80-bit constant with more bits the nearest double is taken.
#include "x87_number.hpp"

namespace nue::legacy::x86 {
using namespace x87;

void x87_fld_f80(X86Context& ctx, uint64_t significand, uint16_t sign_exponent) { push(ctx, number(X87Tbyte{significand, sign_exponent})); }

X87Tbyte x87_fst_f80(X86Context& ctx) {
    if (x87_empty(ctx, 1u << ctx.ftop)) { x87_underflow(ctx); return {0xC000000000000000ull, 0xFFFF}; }
    return tbyte(number(ctx, ctx.ftop));
}

void x87_fbld(X86Context& ctx, uint64_t lo, uint16_t hi) {
    uint64_t v = (hi >> 4 & 15) * 10u + (hi & 15u);
    for (int digit = 15; digit >= 0; --digit) v = v * 10 + (lo >> 4 * digit & 15);
    const bool negative = hi >> 15;
    if (!v) return x87_push(ctx, negative ? -0.0 : 0.0);
    x87_fild64(ctx, negative ? -int64_t(v) : int64_t(v));
}

X87Tbyte x87_fbst(X86Context& ctx) {
    constexpr X87Tbyte kIndefinite = {0xC000000000000000ull, 0xFFFF};
    constexpr uint64_t kLimit = 1000000000000000000ull;
    const unsigned n = ctx.ftop;
    if (x87_empty(ctx, 1u << n)) { x87_underflow(ctx); return kIndefinite; }
    uint64_t v = kLimit;
    bool negative = std::bit_cast<uint64_t>(ctx.st[n].d) >> 63;
    if (ctx.fint >> n & 1) {
        negative = ctx.st[n].i < 0;
        v = negative ? 0 - uint64_t(ctx.st[n].i) : uint64_t(ctx.st[n].i);
    } else {
        const double r = __builtin_fabs(x87_rint(ctx, ctx.st[n].d));
        if (r < double(kLimit)) v = uint64_t(r);
    }
    if (v >= kLimit) { x87_flag(ctx, X87_IE); return kIndefinite; }
    uint64_t lo = 0;
    for (int digit = 0; digit < 16; ++digit, v /= 10) lo |= v % 10 << 4 * digit;
    return {lo, uint16_t(unsigned(negative) << 15 | unsigned(v / 10) << 4 | unsigned(v % 10))};
}

}  // namespace nue::legacy::x86
