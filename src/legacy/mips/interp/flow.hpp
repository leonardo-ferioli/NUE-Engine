// Branches and jumps. Each one reads its registers and decides, writes its link, and leaves in `pending` what happens after the instruction in its delay slot, which step() runs like any other. So nothing here is a
// special case: a slot that changes what its branch looked at, a slot that is reached by another jump, a system call in a slot.
//
// A branch in the delay slot of a branch that is taken, which the architecture leaves open, is carried out too: one instruction runs where the first one goes, as the slot of the second one, and then the second one's
// target follows. On the PlayStation 2 that target is counted from the second branch itself (recorded: ps2autotests, cpu/ee/branchdelay). On the R3000A and the VR4300 it is counted from the slot of the second one,
// which is where the first one goes: so ares has it for both, and SingleStepTests/r3000 in its vectors. Nothing is known of the PSP; it does as the PlayStation 2.
#pragma once

#include "frame.hpp"
#include "nue_legacy/mips/ops/fpu.hpp"

namespace nue::legacy::mips::interp {

// The condition of coprocessor 1 for bc1f and bc1t. The PSP's comes too late for a branch right behind the comparison.
template <class Context> inline bool condition1(Frame<Context>& f) {
    if constexpr (std::is_same_v<Context, AllegrexContext>) if (f.behind_compare) return ops::fpu::condition_behind_compare(f.ctx);
    return (f.ctx.fcr31 & kFcr31Condition) != 0;
}

// Carries out f.word when it transfers control: true, and ctx.pc is at the next instruction.
template <class Context> inline bool flow(Frame<Context>& f) {
    constexpr bool r5900 = std::is_same_v<Context, R5900Context>, allegrex = std::is_same_v<Context, AllegrexContext>;
    const Word w = f.word;
    const int64_t a = int64_t(f.a);
    const unsigned rt = w.rt();
    const uint32_t from = r5900 || allegrex ? f.pc + 4 : f.next;                             // the slot, from which targets and links are counted
    const auto go = [&](bool taken, uint32_t target) {
        f.pending.slot = true;
        f.pending.taken = taken;
        f.pending.target = target;
        f.ctx.pc = f.next;
        return true;
    };
    const auto branch = [&](bool taken, bool likely) {
        if (likely && !taken) {                                                                // the slot does not run
            f.skips = true;
            f.ctx.pc = f.next + 4;
            return true;
        }
        return go(taken, from + (uint32_t(w.simm()) << 2));
    };
    const auto link = [&](unsigned to) { f.write32(to, from + 4); };                          // written whether the branch is taken or not

    switch (w.op()) {
    case 0x00:
        if (w.function() == 0x09) link(w.rd());                                                // jalr; the target was read before
        else if (w.function() != 0x08) return false;
        return go(true, uint32_t(f.a));
    case 0x01: {
        const bool taken = rt & 1 ? a >= 0 : a < 0;
        if constexpr (mips1<Context>) {                                                        // it looks at bit 0 and at whether the others say `link`: every number of rt is one of the four
            if ((rt & 0x1E) == 0x10) link(31);
            return branch(taken, false);
        }
        if (rt & 0x0C) return false;                                                           // traps, mtsab, mtsah: 0 to 3 and 0x10 to 0x13 are branches
        if (rt & 0x10) link(31);
        return branch(taken, (rt & 2) != 0);
    }
    case 0x03: link(31); [[fallthrough]];
    case 0x02: return go(true, (from & 0xF0000000u) | (w.bits & 0x03FFFFFFu) << 2);
    case 0x04: return branch(f.a == f.b, false);
    case 0x05: return branch(f.a != f.b, false);
    case 0x06: return branch(a <= 0, false);
    case 0x07: return branch(a > 0, false);
    default: break;
    }
    if constexpr (!mips1<Context>) {
        switch (w.op()) {
        case 0x14: return branch(f.a == f.b, true);
        case 0x15: return branch(f.a != f.b, true);
        case 0x16: return branch(a <= 0, true);
        case 0x17: return branch(a > 0, true);
        default: break;
        }
        if (w.rs() != 0x08 || w.op() < 0x10 || w.op() > 0x12) return false;
        const bool when = (rt & 1) != 0, likely = (rt & 2) != 0;
        if constexpr (allegrex) if (w.op() == 0x12) return branch((f.ctx.vfpu_control[3] >> (rt >> 2) & 1) == (when ? 1u : 0u), likely);                // bvf, bvt
        if (rt > 3) return false;
        if (w.op() == 0x10) return branch(((f.ctx.host->cop0_read(f.ctx, 32) & 1) != 0) == when, likely);                                          // the condition line: host.hpp
        if (w.op() == 0x11) return branch(condition1(f) == when, likely);
        if constexpr (r5900) {                                                                 // bc2f, bc2t: whether vector unit 1 runs
            const uint64_t running = f.ctx.host->cop2(f.ctx, f.base, f.pc, Host<Context>::Cop2::read_control, 29, 0);
            return branch(((running & 0x100) != 0) == when, likely);
        }
    }
    return false;
}

}  // namespace nue::legacy::mips::interp
