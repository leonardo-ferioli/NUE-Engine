// What an integer instruction means when it is more than a line of C++. Generated code and the interpreter call the same functions, so each meaning is written once. T, S, Q, M: ctx.t, ctx.s, ctx.q, ctx.m.
// Sums are done on unsigned numbers: guests overflow, and in C++ a signed number must not.
#pragma once

#include "nue_legacy/sh/context.hpp"

namespace nue::legacy::sh::ops::integer {

inline uint32_t addc(Context& ctx, uint32_t n, uint32_t m) { const uint64_t v = uint64_t(n) + m + ctx.t; ctx.t = uint32_t(v >> 32); return uint32_t(v); }
inline uint32_t subc(Context& ctx, uint32_t n, uint32_t m) { const uint64_t v = uint64_t(n) - m - ctx.t; ctx.t = uint32_t(v >> 32) & 1; return uint32_t(v); }
inline uint32_t negc(Context& ctx, uint32_t m) { return subc(ctx, 0, m); }
inline uint32_t addv(Context& ctx, uint32_t n, uint32_t m) { const uint32_t v = n + m; ctx.t = (~(n ^ m) & (n ^ v)) >> 31; return v; }
inline uint32_t subv(Context& ctx, uint32_t n, uint32_t m) { const uint32_t v = n - m; ctx.t = ((n ^ m) & (n ^ v)) >> 31; return v; }

inline uint32_t cmp_str(uint32_t n, uint32_t m) {                                   // one of the four bytes is the same
    const uint32_t v = n ^ m;
    return !(v & 0xFF000000u) || !(v & 0x00FF0000u) || !(v & 0x0000FF00u) || !(v & 0x000000FFu);
}

inline uint32_t swap_b(uint32_t m) { return (m & 0xFFFF0000u) | (m & 0xFF) << 8 | (m >> 8 & 0xFF); }
inline uint32_t swap_w(uint32_t m) { return m << 16 | m >> 16; }

inline uint32_t rotcl(Context& ctx, uint32_t n) { const uint32_t v = n << 1 | ctx.t; ctx.t = n >> 31; return v; }
inline uint32_t rotcr(Context& ctx, uint32_t n) { const uint32_t v = n >> 1 | ctx.t << 31; ctx.t = n & 1; return v; }

// `shad`, `shld`: by the low five bits, to the right when m is negative; 32 when those bits are 0 then.
inline uint32_t shad(uint32_t n, uint32_t m) {
    if (!(m >> 31)) return n << (m & 31);
    const uint32_t by = (~m & 31) + 1;
    return by == 32 ? uint32_t(int32_t(n) >> 31) : uint32_t(int32_t(n) >> by);
}
inline uint32_t shld(uint32_t n, uint32_t m) {
    if (!(m >> 31)) return n << (m & 31);
    const uint32_t by = (~m & 31) + 1;
    return by == 32 ? 0 : n >> by;
}

// ---- division: one bit of the quotient for each `div1`
inline void div0s(Context& ctx, uint32_t n, uint32_t m) { ctx.q = n >> 31; ctx.m = m >> 31; ctx.t = ctx.q ^ ctx.m; }
inline void div0u(Context& ctx) { ctx.q = ctx.m = ctx.t = 0; }
inline uint32_t div1(Context& ctx, uint32_t n, uint32_t m) {
    const uint32_t old_q = ctx.q, shifted = n << 1 | ctx.t, top = n >> 31;
    const bool add = old_q != ctx.m;
    const uint32_t v = add ? shifted + m : shifted - m;
    const uint32_t carry = add ? v < shifted : v > shifted;
    ctx.q = top ^ ctx.m ^ carry;
    ctx.t = ctx.q == ctx.m;
    return v;
}

// ---- products
inline uint64_t mac(const Context& ctx) { return uint64_t(ctx.mach) << 32 | ctx.macl; }
inline void set_mac(Context& ctx, uint64_t v) { ctx.mach = uint32_t(v >> 32); ctx.macl = uint32_t(v); }
inline void dmuls_l(Context& ctx, uint32_t n, uint32_t m) { set_mac(ctx, uint64_t(int64_t(int32_t(n)) * int32_t(m))); }
inline void dmulu_l(Context& ctx, uint32_t n, uint32_t m) { set_mac(ctx, uint64_t(n) * m); }

// `mac.w` of two 16-bit numbers. With S the sum is MACL alone, kept within 32 bits; bit 0 of MACH is set when it did not fit.
inline void mac_w(Context& ctx, uint16_t n, uint16_t m) {
    const int64_t product = int64_t(int16_t(n)) * int16_t(m);
    if (!ctx.s) { set_mac(ctx, mac(ctx) + uint64_t(product)); return; }
    const int64_t sum = int64_t(int32_t(ctx.macl)) + product;
    if (sum > INT32_MAX) { ctx.macl = 0x7FFFFFFFu; ctx.mach |= 1; }
    else if (sum < INT32_MIN) { ctx.macl = 0x80000000u; ctx.mach |= 1; }
    else ctx.macl = uint32_t(int32_t(sum));
}
// `mac.l`. With S the sum is kept within 48 bits. The rule for an accumulator that was outside of them already: research/cpu_sh.md 2.5, the model that agrees with two independent emulators.
inline void mac_l(Context& ctx, uint32_t n, uint32_t m) {
    const uint64_t product = uint64_t(int64_t(int32_t(n)) * int32_t(m));
    uint64_t sum = mac(ctx) + product;
    if (ctx.s && sum > 0x00007FFFFFFFFFFFull && sum < 0xFFFF800000000000ull) sum = product >> 63 ? 0xFFFF800000000000ull : 0x00007FFFFFFFFFFFull;
    set_mac(ctx, sum);
}

}  // namespace nue::legacy::sh::ops::integer
