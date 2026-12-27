// The interpreter with one mistake at a time, put in on purpose: mistakes that are easy to make, several of which other recompilers of this processor had (research, cpu_sh.md 2.5 and 3.1). The test runs the cases of that
// instruction again with each of them, and has to notice.
#pragma once

#include "nue_legacy/sh/ops/integer.hpp"
#include "nue_legacy/sh/ops/status.hpp"
#include "nue_legacy/sh/ops/vector.hpp"
#include "single_machine.hpp"

namespace nue::legacy::sh::test {

struct MistakeCase {
    const char* group;                                           // of the interpreter: the file that would have it
    const char* what;
    isa::Op op;                                                  // of the instruction, or of the jump with the slot
    std::function<void(const isa::Instruction& i, Context& ctx, uint8_t* base)> run;
};

template <class M, Profile P> std::vector<MistakeCase> mistakes(const interp::Interpreter& right) {
    using isa::Instruction;
    using isa::Op;
    using namespace ops;
    const auto slot = [](const Context& ctx, const uint8_t* base) { return isa::decode(ctx.pc + 2, load_memory<M, uint16_t>(base, ctx.pc + 2), P); };
    std::vector<MistakeCase> out = {
        {"integer", "addc drops the carry", Op::addc, [&right](const Instruction&, Context& ctx, uint8_t* base) { ctx.t = 0; right.step(ctx, base); }},
        {"integer", "and #imm extends the sign", Op::and_imm,
         [&right](const Instruction& i, Context& ctx, uint8_t* base) { const uint32_t before = ctx.r[0]; right.step(ctx, base); ctx.r[0] = before & uint32_t(i.simm()); }},
        {"integer", "a product costs one cycle", Op::mul_l, [&right](const Instruction&, Context& ctx, uint8_t* base) { right.step(ctx, base); --ctx.cycles; }},
        {"memory", "mac.w forgets bit 0 of MACH", Op::mac_w,
         [&right](const Instruction&, Context& ctx, uint8_t* base) { const uint32_t before = ctx.mach; right.step(ctx, base); if (ctx.s) ctx.mach = before; }},
        {"memory", "mov.l @Rn+,Rn moves the number that was loaded", Op::mov_l_load_inc, [&right](const Instruction& i, Context& ctx, uint8_t* base) { right.step(ctx, base); if (i.n == i.m) ctx.r[i.n] += 4; }},
        {"memory", "mov.w does not extend the sign", Op::mov_w_load, [&right](const Instruction& i, Context& ctx, uint8_t* base) { right.step(ctx, base); ctx.r[i.n] &= 0xFFFF; }},
        {"system", "SR keeps bits that the processor does not have", Op::ldc_sr,
         [&right](const Instruction& i, Context& ctx, uint8_t* base) { const uint32_t v = ctx.r[i.m]; right.step(ctx, base); ctx.sr = v & ~kSrSeparate; }},
        {"control", "bt/s decides after its slot", Op::bt_s,
         [&right, slot](const Instruction&, Context& ctx, uint8_t* base) {
             const Op s = slot(ctx, base).op;
             if (s == Op::clrt) ctx.t = 0;
             if (s == Op::sett) ctx.t = 1;
             right.step(ctx, base);
         }},
        {"control", "jsr reads its register after its slot", Op::jsr,
         [&right, slot](const Instruction& i, Context& ctx, uint8_t* base) {
             const Instruction s = slot(ctx, base);
             if (s.op == Op::mov_imm && s.n == i.m) ctx.r[i.m] = uint32_t(s.simm());
             right.step(ctx, base);
         }},
        {"control", "rts reads PR after its slot", Op::rts,
         [&right, slot](const Instruction&, Context& ctx, uint8_t* base) { const Instruction s = slot(ctx, base); if (s.op == Op::lds_pr) ctx.pr = ctx.r[s.m]; right.step(ctx, base); }},
        {"control", "the slot of bsr sees the old PR", Op::bsr,
         [&right, slot](const Instruction&, Context& ctx, uint8_t* base) {
             const Instruction s = slot(ctx, base);
             const uint32_t before = ctx.pr;
             right.step(ctx, base);
             if (s.op == Op::sts_pr) ctx.r[s.n] = before;
         }},
        {"control", "the slot of rte sees the old status register", Op::rte,
         [&right, slot](const Instruction&, Context& ctx, uint8_t* base) {
             const Instruction s = slot(ctx, base);
             const uint32_t before = status::read_sr(ctx);
             right.step(ctx, base);
             if (s.op == Op::stc_sr) ctx.r[s.n] = before;
         }},
    };
    if constexpr (P == Profile::sh4) {
        const std::vector<MistakeCase> more = {
            {"system", "ldc.l @Rm+,SR moves Rm in the bank that comes", Op::ldc_l_sr,
             [&right](const Instruction& i, Context& ctx, uint8_t* base) {
                 const bool before = status::second_bank(ctx.sr);
                 right.step(ctx, base);
                 if (i.m < 8 && status::second_bank(ctx.sr) != before) { ctx.bank[i.m] -= 4; ctx.r[i.m] += 4; }
             }},
            {"fpu", "fadd rounds to the nearest, whatever FPSCR says", Op::fadd,
             [&right](const Instruction&, Context& ctx, uint8_t* base) { set_float_modes(ctx.fpscr & kFpscrDn); right.step(ctx, base); set_float_modes(ctx.fpscr); }},
            {"fpu", "fmac rounds the product too", Op::fmac,
             [&right](const Instruction& i, Context& ctx, uint8_t* base) {
                 volatile float a = fpu::to_float(ctx.fr[0]), b = fpu::to_float(ctx.fr[i.m]), c = fpu::to_float(ctx.fr[i.n]);
                 right.step(ctx, base);
                 set_float_modes(ctx.fpscr);                     // again: the compiler does not move what is volatile before it
                 volatile float product = a * b;
                 volatile float sum = product + c;
                 ctx.fr[i.n] = fpu::single(sum);
             }},
            {"fpu", "the halves of a pair in memory are exchanged", Op::fmov_load,
             [&right](const Instruction& i, Context& ctx, uint8_t* base) { right.step(ctx, base); if (ctx.fpscr & kFpscrSz) { uint32_t* pair = fpu::pair_at(ctx, i.n); std::swap(pair[0], pair[1]); } }},
        };
        out.insert(out.end(), more.begin(), more.end());
    }
    return out;
}

}  // namespace nue::legacy::sh::test
