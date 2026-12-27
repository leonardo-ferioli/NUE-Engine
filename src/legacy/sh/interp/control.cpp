// Jumps, calls, returns with their delay slots, `trapa` and `sleep`. The order of a delayed jump: what decides it (T, the register, PR, what `rte` takes back) is read, a call writes PR, the instruction in the slot runs, then the
// jump takes effect. So a slot that changes T, the register or PR does not change where the jump goes, and the slot of a call sees the new PR.
#include "interp/processor.hpp"

#include "emit/flow_cost.hpp"

namespace nue::legacy::sh::interp {
namespace {

// `rte`: takes back what the entry of the exception saved, before the slot, and returns where the program goes. The same as leave_exception (exceptions.hpp), whose memory is a type that is not known here.
uint32_t leave_exception(const Processor& p) {
    Context& ctx = p.ctx;
    ctx.yield_at = 0;                                            // what waited behind the mask is looked at next
    if (p.profile == Profile::sh4) {
        const uint32_t to = ctx.spc;
        p.write_sr(ctx.ssr);
        return to;
    }
    const uint32_t to = p.load(ctx.r[15], 4), sr = p.load(ctx.r[15] + 4, 4);
    ctx.r[15] += 8;
    p.write_sr(sr);
    return to;
}

// The instruction behind `jump`, which goes to `to`. True: it is a `sleep`, which stops the processor when the jump is done.
bool run_slot(const Processor& p, const Instruction& jump, uint32_t to) {
    Context& ctx = p.ctx;
    const Instruction i = p.fetch(jump.address + 2);
    const char* const name = isa::row(jump.op).name;
    if (!i.valid()) fatal("sh: %04X at %08X, in the delay slot of %s, is not an instruction of this processor", unsigned(i.word), unsigned(i.address), name);
    if (i.is(isa::kNotInSlot) || (i.is(isa::kPcRelative) && p.profile == Profile::sh4))
        fatal("sh: %s at %08X cannot stand in a delay slot (of %s)", isa::row(i.op).name, unsigned(i.address), name);
    ctx.cycles += recomp::cost_of(i.op);
    if (i.op == Op::sleep) return true;
    p.execute(i, to - 2);                                        // on the SH-2 what counts from the program counter counts from where the jump goes, when it is not taken as well
    if (i.op == Op::ldc_sr || i.op == Op::ldc_l_sr) ctx.yield_at = 0;                    // no interrupt comes between a jump and its slot
    return false;
}

}  // namespace

Went run_jump(const Processor& p, const Instruction& i) {
    Context& ctx = p.ctx;
    const bool delayed = i.is(isa::kDelayed);
    const uint32_t next = i.address + (delayed ? 4 : 2), m = ctx.r[i.m];
    Went went;
    uint32_t to = next;
    switch (i.op) {
        case Op::bt: case Op::bt_s: if (ctx.t) { to = i.target(); went.where = Went::branch; } break;
        case Op::bf: case Op::bf_s: if (!ctx.t) { to = i.target(); went.where = Went::branch; } break;
        case Op::bra: to = i.target(); went.where = Went::branch; break;
        case Op::braf: to = i.address + 4 + m; went.where = Went::jump; break;
        case Op::jmp: to = m; went.where = Went::jump; break;
        case Op::bsr: to = i.target(); went = {Went::call, next}; break;
        case Op::bsrf: to = i.address + 4 + m; went = {Went::call, next}; break;
        case Op::jsr: to = m; went = {Went::call, next}; break;
        case Op::rts: to = ctx.pr; went.where = Went::away; break;
        case Op::rte: to = leave_exception(p); went.where = Went::away; break;
        default: fatal("sh: nobody interprets the jump %s, at %08X", isa::row(i.op).name, unsigned(i.address));
    }
    if (went.where == Went::call) ctx.pr = next;
    const bool sleeps = delayed && run_slot(p, i, to);
    ctx.pc = to;
    if (sleeps) {
        p.outside([&](Host& host) { host.sleep(ctx, p.base); });
        if (ctx.pc != to) return {Went::away, 0};
    }
    return went;
}

// The host gets the address behind the instruction, and may change it: the guest's own handler answers the trap, what wakes the processor sends it somewhere else.
Went run_stop(const Processor& p, const Instruction& i) {
    Context& ctx = p.ctx;
    const uint32_t next = i.address + 2;
    ctx.pc = next;
    if (i.op == Op::trapa) {
        p.outside([&](Host& host) { host.trapa(ctx, p.base, i.address, i.uimm()); });
        return ctx.pc == next ? Went{} : Went{Went::call, next};
    }
    p.outside([&](Host& host) { host.sleep(ctx, p.base); });
    return ctx.pc == next ? Went{} : Went{Went::away, 0};
}

}  // namespace nue::legacy::sh::interp
