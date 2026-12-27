// `ldc`, `stc`, `lds`, `sts` of every register but FPSCR and FPUL (fpu.cpp), and the instructions that set or clear one thing. What comes after a write of SR is Interpreter::advance's, or that of the jump whose slot it is in.
#include "interp/processor.hpp"

namespace nue::legacy::sh::interp {
namespace {

// The register that an instruction moves, and how: from a general register or from the stack that it points to, or to one of the two.
struct Move {
    enum How : uint8_t { none, load, pop, store, push } how = none;
    uint32_t* reg = nullptr;
};
Move move_of(Context& ctx, const Instruction& i) {
    switch (i.op) {
        case Op::ldc_gbr: return {Move::load, &ctx.gbr};
        case Op::ldc_l_gbr: return {Move::pop, &ctx.gbr};
        case Op::stc_gbr: return {Move::store, &ctx.gbr};
        case Op::stc_l_gbr: return {Move::push, &ctx.gbr};
        case Op::ldc_vbr: return {Move::load, &ctx.vbr};
        case Op::ldc_l_vbr: return {Move::pop, &ctx.vbr};
        case Op::stc_vbr: return {Move::store, &ctx.vbr};
        case Op::stc_l_vbr: return {Move::push, &ctx.vbr};
        case Op::ldc_ssr: return {Move::load, &ctx.ssr};
        case Op::ldc_l_ssr: return {Move::pop, &ctx.ssr};
        case Op::stc_ssr: return {Move::store, &ctx.ssr};
        case Op::stc_l_ssr: return {Move::push, &ctx.ssr};
        case Op::ldc_spc: return {Move::load, &ctx.spc};
        case Op::ldc_l_spc: return {Move::pop, &ctx.spc};
        case Op::stc_spc: return {Move::store, &ctx.spc};
        case Op::stc_l_spc: return {Move::push, &ctx.spc};
        case Op::ldc_dbr: return {Move::load, &ctx.dbr};
        case Op::ldc_l_dbr: return {Move::pop, &ctx.dbr};
        case Op::stc_dbr: return {Move::store, &ctx.dbr};
        case Op::stc_l_dbr: return {Move::push, &ctx.dbr};
        case Op::stc_sgr: return {Move::store, &ctx.sgr};
        case Op::stc_l_sgr: return {Move::push, &ctx.sgr};
        // The banked registers of the table are the ones that are not active, whichever of the two banks that is; so are those of the context.
        case Op::ldc_bank: return {Move::load, &ctx.bank[i.n & 7]};
        case Op::ldc_l_bank: return {Move::pop, &ctx.bank[i.n & 7]};
        case Op::stc_bank: return {Move::store, &ctx.bank[i.m & 7]};
        case Op::stc_l_bank: return {Move::push, &ctx.bank[i.m & 7]};
        case Op::lds_mach: return {Move::load, &ctx.mach};
        case Op::lds_l_mach: return {Move::pop, &ctx.mach};
        case Op::sts_mach: return {Move::store, &ctx.mach};
        case Op::sts_l_mach: return {Move::push, &ctx.mach};
        case Op::lds_macl: return {Move::load, &ctx.macl};
        case Op::lds_l_macl: return {Move::pop, &ctx.macl};
        case Op::sts_macl: return {Move::store, &ctx.macl};
        case Op::sts_l_macl: return {Move::push, &ctx.macl};
        case Op::lds_pr: return {Move::load, &ctx.pr};
        case Op::lds_l_pr: return {Move::pop, &ctx.pr};
        case Op::sts_pr: return {Move::store, &ctx.pr};
        case Op::sts_l_pr: return {Move::push, &ctx.pr};
        default: return {};
    }
}

}  // namespace

bool run_system(const Processor& p, const Instruction& i) {
    Context& ctx = p.ctx;
    uint32_t &n = ctx.r[i.n], &m = ctx.r[i.m];
    const Move move = move_of(ctx, i);
    switch (move.how) {
        case Move::load: *move.reg = m; return true;
        case Move::pop: *move.reg = p.load(m, 4); m += 4; return true;
        case Move::store: n = *move.reg; return true;
        case Move::push: p.store(n - 4, *move.reg, 4); n -= 4; return true;
        case Move::none: break;
    }
    switch (i.op) {
        case Op::ldc_sr: p.write_sr(m); break;
        // Rm moves before SR is written: behind it the register may be another bank's.
        case Op::ldc_l_sr: { const uint32_t value = p.load(m, 4); m += 4; p.write_sr(value); break; }
        case Op::stc_sr: n = ops::status::read_sr(ctx); break;
        case Op::stc_l_sr: p.store(n - 4, ops::status::read_sr(ctx), 4); n -= 4; break;
        case Op::clrt: ctx.t = 0; break;
        case Op::sett: ctx.t = 1; break;
        case Op::clrs: ctx.s = 0; break;
        case Op::sets: ctx.s = 1; break;
        case Op::clrmac: ctx.mach = ctx.macl = 0; break;
        // Loads the translation buffer, which nothing asks while the memory management unit is off.
        case Op::ldtlb: case Op::nop: break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::interp
