// What the program counter, the interrupts and the SPU's own channels ask for. Used by the interpreter, and for the recompiled code. Not part of ops.h: it knows the host.
//
// Interrupts. There is one: an event that waits and is enabled, while the program allows interrupts. Its handler is at address 0, SRR0 says where to go on. The program allows
// and forbids them with two bits of the branches to a register, and only when the branch is taken: "ila $2, next; bie $2" is the idiom for "allow them from here on".
//
// The console may take one between any two instructions. Here it is taken after a branch and after a channel, which every loop that waits has.
#pragma once
#include "nue_legacy/cell_spu/host.hpp"

namespace nue::legacy::cell_spu {

// The bits E and D of a branch to a register that is taken. Both together have no meaning; D counts then, as in other implementations.
inline void spu_allow_interrupts(SPUContext& ctx, bool enable, bool disable) {
    if (disable) ctx.interrupts = 0;
    else if (enable) ctx.interrupts = 1;
}
// With ctx.pc at the instruction that comes next. True: an interrupt was taken, and ctx.pc is 0.
inline bool spu_take_interrupt(SPUContext& ctx) {
    if (!ctx.interrupts || ctx.leave || !ctx.host->event_pending(ctx)) [[likely]] return false;
    ctx.srr0 = ctx.pc & kCodeMask;
    ctx.interrupts = 0;
    ctx.pc = 0;
    return true;
}
// What brsl, bisl and their like leave in rt: the address after them, and 0 in the other words.
inline SPURegister spu_link(uint32_t next) { SPURegister r; spu_preferred(r, next & kCodeMask); return r; }

// ---- rdch, rchcnt, wrch with a number that is known: the channels of the processor itself, and the host for all others.
inline uint32_t spu_read_channel(SPUContext& ctx, uint32_t channel) {
    if (channel == RdMachStat) return ctx.interrupts & 1;               // bit 1, "isolated", is never set for a program that a game starts
    if (channel == RdSRR0) return ctx.srr0;
    return ctx.host->read(ctx, channel);
}
inline uint32_t spu_count_channel(SPUContext& ctx, uint32_t channel) {
    if (channel == RdMachStat || channel == RdSRR0 || channel == WrSRR0) return 1;
    return ctx.host->count(ctx, channel);
}
inline void spu_write_channel(SPUContext& ctx, uint32_t channel, uint32_t value) {
    if (channel == WrSRR0) ctx.srr0 = value & kCodeMask;
    else ctx.host->write(ctx, channel, value);
}

}  // namespace nue::legacy::cell_spu
