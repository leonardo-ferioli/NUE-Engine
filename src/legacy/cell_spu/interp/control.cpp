// Instructions that touch the local store, the program counter or the machine around the SPU.
#include "nue_legacy/cell_spu/ops/control.h"
#include "interp/interpreter.hpp"
#include "nue_legacy/cell_spu/ops.h"

namespace nue::legacy::cell_spu::interp {
namespace {
using isa::Insn;
using isa::Op;

void go(SPUContext& ctx, uint32_t to) {
    ctx.pc = to & kCodeMask;
    spu_take_interrupt(ctx);
}
void go(SPUContext& ctx, uint32_t to, const Insn& n) {                  // to a register: E and D are part of it
    spu_allow_interrupts(ctx, n.enables(), n.disables());
    go(ctx, to);
}
// An assert of the program. The SPU stands still after it, also when the host has nothing to say.
void halt(SPUContext& ctx) {
    ctx.host->halt(ctx);
    if (!ctx.leave) ctx.leave = kHalted;
}
void illegal(SPUContext& ctx, uint32_t pc, uint32_t word) {
    ctx.pc = pc;
    ctx.host->illegal(ctx, pc, word);
    if (!ctx.leave) ctx.leave = kHalted;
}
// Channel 14 can only be written, 13 and 15 only be read. All others are the host's business.
bool wrong_way(const Insn& n) { return n.op == Op::rdch ? n.ra == WrSRR0 : n.op == Op::wrch && (n.ra == RdMachStat || n.ra == RdSRR0); }
}  // namespace

void control(SPUContext& ctx, const Insn& n, uint32_t pc) {
    SPURegister& t = ctx.r[n.rt];
    const SPURegister &a = ctx.r[n.ra], &b = ctx.r[n.rb];
    const uint32_t next = ctx.pc, there = pc + uint32_t(n.imm);         // where it leads when it counts from here
    switch (n.op) {
        case Op::lqd: t = spu_load(ctx.ls, a.u32[3] + uint32_t(n.imm)); break;
        case Op::lqx: t = spu_load(ctx.ls, a.u32[3] + b.u32[3]); break;
        case Op::lqa: t = spu_load(ctx.ls, uint32_t(n.imm)); break;
        case Op::lqr: t = spu_load(ctx.ls, there); break;
        case Op::stqd: spu_store(ctx.ls, a.u32[3] + uint32_t(n.imm), t); break;
        case Op::stqx: spu_store(ctx.ls, a.u32[3] + b.u32[3], t); break;
        case Op::stqa: spu_store(ctx.ls, uint32_t(n.imm), t); break;
        case Op::stqr: spu_store(ctx.ls, there, t); break;

        case Op::heq: if (spu_heq(a, b)) halt(ctx); break;
        case Op::hgt: if (spu_hgt(a, b)) halt(ctx); break;
        case Op::hlgt: if (spu_hlgt(a, b)) halt(ctx); break;
        case Op::heqi: if (spu_heqi(a, n.imm)) halt(ctx); break;
        case Op::hgti: if (spu_hgti(a, n.imm)) halt(ctx); break;
        case Op::hlgti: if (spu_hlgti(a, n.imm)) halt(ctx); break;

        case Op::br: go(ctx, there); break;
        case Op::bra: go(ctx, uint32_t(n.imm)); break;
        case Op::brsl: t = spu_link(next); go(ctx, there); break;
        case Op::brasl: t = spu_link(next); go(ctx, uint32_t(n.imm)); break;
        case Op::brz: if (spu_is_zero(t)) go(ctx, there); break;
        case Op::brnz: if (spu_not_zero(t)) go(ctx, there); break;
        case Op::brhz: if (spu_half_is_zero(t)) go(ctx, there); break;
        case Op::brhnz: if (spu_half_not_zero(t)) go(ctx, there); break;

        case Op::bi: go(ctx, a.u32[3], n); break;
        case Op::biz: if (spu_is_zero(t)) go(ctx, a.u32[3], n); break;
        case Op::binz: if (spu_not_zero(t)) go(ctx, a.u32[3], n); break;
        case Op::bihz: if (spu_half_is_zero(t)) go(ctx, a.u32[3], n); break;
        case Op::bihnz: if (spu_half_not_zero(t)) go(ctx, a.u32[3], n); break;
        case Op::iret: go(ctx, ctx.srr0, n); break;
        case Op::bisl: {
            const uint32_t to = a.u32[3];                               // the link may go into the same register
            t = spu_link(next);
            go(ctx, to, n);
            break;
        }
        case Op::bisled: {                                              // only when an event is waiting; the link is set in any case
            const uint32_t to = a.u32[3];
            t = spu_link(next);
            if (ctx.host->count(ctx, RdEventStat)) go(ctx, to, n);
            break;
        }

        case Op::hbr: case Op::hbra: case Op::hbrr: case Op::nop: case Op::lnop: case Op::dsync: break;
        case Op::sync: code_written(ctx, 0, kLocalStore); break;        // a program says so after it has changed its own code; it does not say where
        case Op::stop: ctx.host->stop(ctx, uint32_t(n.imm)); break;
        case Op::stopd: ctx.host->stop(ctx, 0x3FFF); break;             // the same with a wait for the registers in it, and a code of its own

        case Op::mfspr: t = SPURegister{}; break;                       // an SPU has no special registers that a program could use: they read as 0
        case Op::mtspr: break;
        case Op::rdch: {
            if (wrong_way(n)) return illegal(ctx, pc, n.word);
            const uint32_t v = spu_read_channel(ctx, n.ra);
            spu_preferred(t, v);
            spu_take_interrupt(ctx);
            break;
        }
        case Op::rchcnt: {
            const uint32_t v = spu_count_channel(ctx, n.ra);
            spu_preferred(t, v);
            break;
        }
        case Op::wrch:
            if (wrong_way(n)) return illegal(ctx, pc, n.word);
            spu_write_channel(ctx, n.ra, t.u32[3]);
            spu_take_interrupt(ctx);
            break;

        default: illegal(ctx, pc, n.word); break;
    }
}

}  // namespace nue::legacy::cell_spu::interp
