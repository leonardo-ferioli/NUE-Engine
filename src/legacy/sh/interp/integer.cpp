// Moves between registers, arithmetic, logic, shifts, comparisons, products, steps of a division. The rows are those of emit/integer.cpp, in the same order.
#include "interp/processor.hpp"
#include "nue_legacy/sh/ops/integer.hpp"

namespace nue::legacy::sh::interp {

bool run_integer(const Processor& p, const Instruction& i) {
    Context& ctx = p.ctx;
    uint32_t &n = ctx.r[i.n], &r0 = ctx.r[0];
    const uint32_t m = ctx.r[i.m];                               // as it was: Rn may be the same register
    const uint32_t number = uint32_t(i.simm()), bits = i.uimm();                         // the same field with its sign, and without
    switch (i.op) {
        // ---- moves
        case Op::mov_reg: n = m; break;
        case Op::mov_imm: n = number; break;
        case Op::movt: n = ctx.t; break;
        case Op::swap_b: n = ops::integer::swap_b(m); break;
        case Op::swap_w: n = ops::integer::swap_w(m); break;
        case Op::xtrct: n = m << 16 | n >> 16; break;
        case Op::exts_b: n = uint32_t(int32_t(int8_t(m))); break;
        case Op::exts_w: n = uint32_t(int32_t(int16_t(m))); break;
        case Op::extu_b: n = m & 0xFF; break;
        case Op::extu_w: n = m & 0xFFFF; break;

        // ---- sums
        case Op::add: n += m; break;
        case Op::add_imm: n += number; break;
        case Op::addc: n = ops::integer::addc(ctx, n, m); break;
        case Op::addv: n = ops::integer::addv(ctx, n, m); break;
        case Op::sub: n -= m; break;
        case Op::subc: n = ops::integer::subc(ctx, n, m); break;
        case Op::subv: n = ops::integer::subv(ctx, n, m); break;
        case Op::neg: n = 0u - m; break;
        case Op::negc: n = ops::integer::negc(ctx, m); break;
        case Op::dt: n -= 1; ctx.t = n == 0; break;

        // ---- comparisons
        case Op::cmp_eq_imm: ctx.t = r0 == number; break;
        case Op::cmp_eq: ctx.t = n == m; break;
        case Op::cmp_hs: ctx.t = n >= m; break;
        case Op::cmp_hi: ctx.t = n > m; break;
        case Op::cmp_ge: ctx.t = int32_t(n) >= int32_t(m); break;
        case Op::cmp_gt: ctx.t = int32_t(n) > int32_t(m); break;
        case Op::cmp_pz: ctx.t = int32_t(n) >= 0; break;
        case Op::cmp_pl: ctx.t = int32_t(n) > 0; break;
        case Op::cmp_str: ctx.t = ops::integer::cmp_str(n, m); break;
        case Op::tst: ctx.t = (n & m) == 0; break;
        case Op::tst_imm: ctx.t = (r0 & bits) == 0; break;

        // ---- logic
        case Op::and_: n &= m; break;
        case Op::or_: n |= m; break;
        case Op::xor_: n ^= m; break;
        case Op::not_: n = ~m; break;
        case Op::and_imm: r0 &= bits; break;
        case Op::or_imm: r0 |= bits; break;
        case Op::xor_imm: r0 ^= bits; break;

        // ---- shifts
        case Op::shll: case Op::shal: ctx.t = n >> 31; n <<= 1; break;
        case Op::shlr: ctx.t = n & 1; n >>= 1; break;
        case Op::shar: ctx.t = n & 1; n = uint32_t(int32_t(n) >> 1); break;
        case Op::rotl: ctx.t = n >> 31; n = n << 1 | ctx.t; break;
        case Op::rotr: ctx.t = n & 1; n = n >> 1 | ctx.t << 31; break;
        case Op::rotcl: n = ops::integer::rotcl(ctx, n); break;
        case Op::rotcr: n = ops::integer::rotcr(ctx, n); break;
        case Op::shll2: n <<= 2; break;
        case Op::shll8: n <<= 8; break;
        case Op::shll16: n <<= 16; break;
        case Op::shlr2: n >>= 2; break;
        case Op::shlr8: n >>= 8; break;
        case Op::shlr16: n >>= 16; break;
        case Op::shad: n = ops::integer::shad(n, m); break;
        case Op::shld: n = ops::integer::shld(n, m); break;

        // ---- division, products. mac.w and mac.l read memory: memory.cpp
        case Op::div0s: ops::integer::div0s(ctx, n, m); break;
        case Op::div0u: ops::integer::div0u(ctx); break;
        case Op::div1: n = ops::integer::div1(ctx, n, m); break;
        case Op::mul_l: ctx.macl = n * m; break;
        case Op::muls_w: ctx.macl = uint32_t(int32_t(int16_t(n)) * int32_t(int16_t(m))); break;
        case Op::mulu_w: ctx.macl = (n & 0xFFFF) * (m & 0xFFFF); break;
        case Op::dmuls_l: ops::integer::dmuls_l(ctx, n, m); break;
        case Op::dmulu_l: ops::integer::dmulu_l(ctx, n, m); break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::interp
