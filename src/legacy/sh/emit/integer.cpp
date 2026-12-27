// Moves between registers, arithmetic, logic, shifts, comparisons, products, steps of a division. What takes more than a line of C++ is in ops/integer.hpp.
#include "emit/groups.hpp"

namespace nue::legacy::sh::recomp {

bool emit_integer(Unit& unit, const Instruction& i) {
    const unsigned n = i.n, m = i.m;
    const unsigned number = unsigned(i.simm()), bits = i.uimm();                         // the same field with its sign, and without
    switch (i.op) {
        // ---- moves
        case Op::mov_reg: unit.line("ctx.r[%u] = ctx.r[%u];", n, m); break;
        case Op::mov_imm: unit.line("ctx.r[%u] = 0x%Xu;", n, number); break;
        case Op::movt: unit.line("ctx.r[%u] = ctx.t;", n); break;
        case Op::swap_b: unit.line("ctx.r[%u] = ops::integer::swap_b(ctx.r[%u]);", n, m); break;
        case Op::swap_w: unit.line("ctx.r[%u] = ops::integer::swap_w(ctx.r[%u]);", n, m); break;
        case Op::xtrct: unit.line("ctx.r[%u] = ctx.r[%u] << 16 | ctx.r[%u] >> 16;", n, m, n); break;
        case Op::exts_b: unit.line("ctx.r[%u] = uint32_t(int32_t(int8_t(ctx.r[%u])));", n, m); break;
        case Op::exts_w: unit.line("ctx.r[%u] = uint32_t(int32_t(int16_t(ctx.r[%u])));", n, m); break;
        case Op::extu_b: unit.line("ctx.r[%u] = ctx.r[%u] & 0xFFu;", n, m); break;
        case Op::extu_w: unit.line("ctx.r[%u] = ctx.r[%u] & 0xFFFFu;", n, m); break;

        // ---- sums
        case Op::add: unit.line("ctx.r[%u] += ctx.r[%u];", n, m); break;
        case Op::add_imm: unit.line("ctx.r[%u] += 0x%Xu;", n, number); break;
        case Op::addc: unit.line("ctx.r[%u] = ops::integer::addc(ctx, ctx.r[%u], ctx.r[%u]);", n, n, m); break;
        case Op::addv: unit.line("ctx.r[%u] = ops::integer::addv(ctx, ctx.r[%u], ctx.r[%u]);", n, n, m); break;
        case Op::sub: unit.line("ctx.r[%u] -= ctx.r[%u];", n, m); break;
        case Op::subc: unit.line("ctx.r[%u] = ops::integer::subc(ctx, ctx.r[%u], ctx.r[%u]);", n, n, m); break;
        case Op::subv: unit.line("ctx.r[%u] = ops::integer::subv(ctx, ctx.r[%u], ctx.r[%u]);", n, n, m); break;
        case Op::neg: unit.line("ctx.r[%u] = 0u - ctx.r[%u];", n, m); break;
        case Op::negc: unit.line("ctx.r[%u] = ops::integer::negc(ctx, ctx.r[%u]);", n, m); break;
        case Op::dt: unit.line("ctx.r[%u] -= 1u; ctx.t = ctx.r[%u] == 0u;", n, n); break;

        // ---- comparisons
        case Op::cmp_eq_imm: unit.line("ctx.t = ctx.r[0] == 0x%Xu;", number); break;
        case Op::cmp_eq: unit.line("ctx.t = ctx.r[%u] == ctx.r[%u];", n, m); break;
        case Op::cmp_hs: unit.line("ctx.t = ctx.r[%u] >= ctx.r[%u];", n, m); break;
        case Op::cmp_hi: unit.line("ctx.t = ctx.r[%u] > ctx.r[%u];", n, m); break;
        case Op::cmp_ge: unit.line("ctx.t = int32_t(ctx.r[%u]) >= int32_t(ctx.r[%u]);", n, m); break;
        case Op::cmp_gt: unit.line("ctx.t = int32_t(ctx.r[%u]) > int32_t(ctx.r[%u]);", n, m); break;
        case Op::cmp_pz: unit.line("ctx.t = int32_t(ctx.r[%u]) >= 0;", n); break;
        case Op::cmp_pl: unit.line("ctx.t = int32_t(ctx.r[%u]) > 0;", n); break;
        case Op::cmp_str: unit.line("ctx.t = ops::integer::cmp_str(ctx.r[%u], ctx.r[%u]);", n, m); break;
        case Op::tst: unit.line("ctx.t = (ctx.r[%u] & ctx.r[%u]) == 0u;", n, m); break;
        case Op::tst_imm: unit.line("ctx.t = (ctx.r[0] & 0x%Xu) == 0u;", bits); break;

        // ---- logic
        case Op::and_: unit.line("ctx.r[%u] &= ctx.r[%u];", n, m); break;
        case Op::or_: unit.line("ctx.r[%u] |= ctx.r[%u];", n, m); break;
        case Op::xor_: unit.line("ctx.r[%u] ^= ctx.r[%u];", n, m); break;
        case Op::not_: unit.line("ctx.r[%u] = ~ctx.r[%u];", n, m); break;
        case Op::and_imm: unit.line("ctx.r[0] &= 0x%Xu;", bits); break;
        case Op::or_imm: unit.line("ctx.r[0] |= 0x%Xu;", bits); break;
        case Op::xor_imm: unit.line("ctx.r[0] ^= 0x%Xu;", bits); break;

        // ---- shifts
        case Op::shll: case Op::shal: unit.line("ctx.t = ctx.r[%u] >> 31; ctx.r[%u] <<= 1;", n, n); break;
        case Op::shlr: unit.line("ctx.t = ctx.r[%u] & 1u; ctx.r[%u] >>= 1;", n, n); break;
        case Op::shar: unit.line("ctx.t = ctx.r[%u] & 1u; ctx.r[%u] = uint32_t(int32_t(ctx.r[%u]) >> 1);", n, n, n); break;
        case Op::rotl: unit.line("ctx.t = ctx.r[%u] >> 31; ctx.r[%u] = ctx.r[%u] << 1 | ctx.t;", n, n, n); break;
        case Op::rotr: unit.line("ctx.t = ctx.r[%u] & 1u; ctx.r[%u] = ctx.r[%u] >> 1 | ctx.t << 31;", n, n, n); break;
        case Op::rotcl: unit.line("ctx.r[%u] = ops::integer::rotcl(ctx, ctx.r[%u]);", n, n); break;
        case Op::rotcr: unit.line("ctx.r[%u] = ops::integer::rotcr(ctx, ctx.r[%u]);", n, n); break;
        case Op::shll2: unit.line("ctx.r[%u] <<= 2;", n); break;
        case Op::shll8: unit.line("ctx.r[%u] <<= 8;", n); break;
        case Op::shll16: unit.line("ctx.r[%u] <<= 16;", n); break;
        case Op::shlr2: unit.line("ctx.r[%u] >>= 2;", n); break;
        case Op::shlr8: unit.line("ctx.r[%u] >>= 8;", n); break;
        case Op::shlr16: unit.line("ctx.r[%u] >>= 16;", n); break;
        case Op::shad: unit.line("ctx.r[%u] = ops::integer::shad(ctx.r[%u], ctx.r[%u]);", n, n, m); break;
        case Op::shld: unit.line("ctx.r[%u] = ops::integer::shld(ctx.r[%u], ctx.r[%u]);", n, n, m); break;

        // ---- division, products. mac.w and mac.l read memory: memory.cpp
        case Op::div0s: unit.line("ops::integer::div0s(ctx, ctx.r[%u], ctx.r[%u]);", n, m); break;
        case Op::div0u: unit.line("ops::integer::div0u(ctx);"); break;
        case Op::div1: unit.line("ctx.r[%u] = ops::integer::div1(ctx, ctx.r[%u], ctx.r[%u]);", n, n, m); break;
        case Op::mul_l: unit.line("ctx.macl = ctx.r[%u] * ctx.r[%u];", n, m); break;
        case Op::muls_w: unit.line("ctx.macl = uint32_t(int32_t(int16_t(ctx.r[%u])) * int32_t(int16_t(ctx.r[%u])));", n, m); break;
        case Op::mulu_w: unit.line("ctx.macl = (ctx.r[%u] & 0xFFFFu) * (ctx.r[%u] & 0xFFFFu);", n, m); break;
        case Op::dmuls_l: unit.line("ops::integer::dmuls_l(ctx, ctx.r[%u], ctx.r[%u]);", n, m); break;
        case Op::dmulu_l: unit.line("ops::integer::dmulu_l(ctx, ctx.r[%u], ctx.r[%u]);", n, m); break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::recomp
