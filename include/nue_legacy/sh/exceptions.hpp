// What the processor does by itself when an interrupt or an exception arrives, for both processors. A bridge delivers an interrupt at a checkpoint like this (ctx.pc is the address the code goes on from):
//
//   for (;;) {
//       clock.service();
//       const Interrupt i = controller.pending(ctx.cpu);
//       if (!accepts<P>(ctx, i)) break;
//       const uint32_t back = ctx.pc;
//       controller.accepted(ctx.cpu, i);
//       enter_interrupt<P, Memory>(ctx, base, i);                  ctx.pc is the handler now
//       enter_guest(ctx);  functions.once(ctx, base);  leave_guest(ctx);
//       if (ctx.pc != back) break;                                 an `rte` to another task, or the processor was parked: the frames below find out by themselves
//   }
//
// What waits behind the mask is looked at again after every `rte`: leave_exception makes the next checkpoint come at once.
#pragma once

#include "nue_legacy/sh/interrupts.hpp"
#include "nue_legacy/sh/memory.hpp"
#include "nue_legacy/sh/ops/status.hpp"

namespace nue::legacy::sh {

// Offsets from VBR (SH-4).
inline constexpr uint32_t kVectorGeneral = 0x100, kVectorTlb = 0x400, kVectorInterrupt = 0x600;

template <Profile P> inline bool accepts(const Context& ctx, const Interrupt& i) {
    if constexpr (P == Profile::sh4) if (ctx.sr & kSrBl) return false;
    return i.level > ops::status::interrupt_mask(ctx);
}

// SH-2: SR and then the address go on the guest's stack, and the handler's address comes from the table at VBR.
template <class M> inline void enter_vector(Context& ctx, uint8_t* base, unsigned vector) {
    store<M, uint32_t>(ctx, base, ctx.r[15] - 4, ops::status::read_sr(ctx));
    store<M, uint32_t>(ctx, base, ctx.r[15] - 8, ctx.pc);
    ctx.r[15] -= 8;
    ctx.pc = load<M, uint32_t>(ctx, base, ctx.vbr + vector * 4);
}
// SH-4: they go in registers, the other bank of r0-r7 becomes active, and the handler is code at a fixed place. INTEVT, EXPEVT and TRA are registers of the console's system layer.
inline void enter_offset(Context& ctx, uint32_t offset) {
    ctx.ssr = ops::status::read_sr(ctx);
    ctx.spc = ctx.pc;
    ctx.sgr = ctx.r[15];
    ops::status::write_sr<Profile::sh4>(ctx, ctx.ssr | kSrMd | kSrRb | kSrBl);
    ctx.pc = ctx.vbr + offset;
}

template <Profile P, class M> inline void enter_interrupt(Context& ctx, [[maybe_unused]] uint8_t* base, const Interrupt& i) {
    if constexpr (P == Profile::sh4) {
        enter_offset(ctx, kVectorInterrupt);
    } else {
        enter_vector<M>(ctx, base, i.code);
        ctx.sr = (ctx.sr & ~kSrMask) | (i.level > 15 ? 15u : i.level) << 4;
    }
}
// `trapa #number` for a console that lets the guest's own handler answer. ctx.pc is the address after the instruction.
template <Profile P, class M> inline void enter_trap(Context& ctx, [[maybe_unused]] uint8_t* base, [[maybe_unused]] unsigned number) {
    if constexpr (P == Profile::sh4) enter_offset(ctx, kVectorGeneral);
    else enter_vector<M>(ctx, base, number);
}

// `rte`: takes back what the entry saved and returns the address to go to. The instruction in its delay slot already sees the restored status register.
template <Profile P, class M> inline uint32_t leave_exception(Context& ctx, [[maybe_unused]] uint8_t* base) {
    ctx.yield_at = 0;
    if constexpr (P == Profile::sh4) {
        const uint32_t to = ctx.spc;
        ops::status::write_sr<P>(ctx, ctx.ssr);
        return to;
    } else {
        const uint32_t to = load<M, uint32_t>(ctx, base, ctx.r[15]);
        const uint32_t sr = load<M, uint32_t>(ctx, base, ctx.r[15] + 4);
        ctx.r[15] += 8;
        ops::status::write_sr<P>(ctx, sr);
        return to;
    }
}

}  // namespace nue::legacy::sh
