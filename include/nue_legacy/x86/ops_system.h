// Helpers of generated code: rdtsc, bound, arpl, sfence, and what the instructions that show the processor's tables answer.
#pragma once
#include "nue_legacy/x86/memory.h"
#include "nue_legacy/x86/ops_arith.h"

namespace nue::legacy::x86 {

// There are no descriptor tables: sgdt and sidt store an empty one, sldt and str the null selector. smsw shows protected mode with a coprocessor (PE MP ET NE).
inline constexpr uint16_t kX86MachineStatus = 0x0033;
X86_INLINE void x86_store_table(X86Context& ctx, uint8_t* base, uint32_t address) {
    x86_store<uint16_t>(ctx, base, address, 0);
    x86_store<uint32_t>(ctx, base, address + 2, 0);
}

X86_INLINE void x86_rdtsc(X86Context& ctx) {
    const uint64_t t = ctx.machine->rdtsc(ctx);
    ctx.eax.u32 = uint32_t(t);
    ctx.edx.u32 = uint32_t(t >> 32);
}

// What was stored before is seen before what is stored after, by the threads behind the chips too. An sfence stands between a command list and the register that starts it.
X86_INLINE void x86_sfence() { __atomic_thread_fence(__ATOMIC_RELEASE); }

// bound: true when `index` is outside the two signed limits at `address`, both allowed.
template <class T> X86_INLINE bool x86_out_of_bounds(X86Context& ctx, uint8_t* base, uint32_t address, T index) {
    const int32_t low = x86_signed<T>(x86_load<T>(ctx, base, address)), high = x86_signed<T>(x86_load<T>(ctx, base, address + uint32_t(sizeof(T)))), i = x86_signed<T>(index);
    return i < low || i > high;
}
// arpl: the privilege of a selector, the lower two bits, is raised to that of another. ZF says that it was.
template <uint32_t N> X86_INLINE uint16_t x86_arpl(X86Flags& f, uint16_t selector, uint16_t other) {
    const bool raise = (selector & 3) < (other & 3);
    if constexpr (N & X86_ZF) f.zf = raise;
    return raise ? uint16_t((selector & ~3) | (other & 3)) : selector;
}

}  // namespace nue::legacy::x86
