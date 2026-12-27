// Helpers of generated code: the flags as a value (lahf sahf pushfd popfd) and the interrupt flag (cli sti).
//
// DF, IF, AC, ID, NT and IOPL live in ctx.eflags; the arithmetic flags are the locals of the function. TF is dropped: single steps are the debugger's.
#pragma once
#include "nue_legacy/x86/memory.h"

namespace nue::legacy::x86 {

inline constexpr uint32_t kX86FlagsKept = 0x00247ED5;            // what popfd can change and pushfd shows; bit 1 is always 1

X86_INLINE void x86_lahf(X86Context& ctx, const X86Flags& f) { ctx.eax.h = uint8_t((f.sf << 7) | (f.zf << 6) | (f.af << 4) | (f.pf << 2) | 2 | f.cf); }
X86_INLINE void x86_sahf(const X86Context& ctx, X86Flags& f) {
    const uint32_t v = ctx.eax.h;
    f.cf = v & 1;
    f.pf = v >> 2 & 1;
    f.af = v >> 4 & 1;
    f.zf = v >> 6 & 1;
    f.sf = v >> 7 & 1;
}

// The machine hears of a change, not of an instruction that changes nothing.
X86_INLINE void x86_set_interrupts(X86Context& ctx, bool on) {
    if (((ctx.eflags & X86_IF) != 0) == on) return;
    ctx.eflags ^= X86_IF;
    ctx.machine->interrupts(ctx, on);
}

// T is uint16_t for pushf and popf with the prefix 66: the lower half.
template <class T> X86_INLINE void x86_pushf(X86Context& ctx, uint8_t* base, const X86Flags& f) {
    x86_save_flags(ctx, f);
    const uint32_t v = (ctx.eflags & kX86FlagsKept) | 2;
    if constexpr (sizeof(T) == 2) x86_push16(ctx, base, uint16_t(v));
    else x86_push32(ctx, base, v);
}
template <class T> X86_INLINE void x86_popf(X86Context& ctx, uint8_t* base, X86Flags& f) {
    constexpr uint32_t kMask = sizeof(T) == 2 ? kX86FlagsKept & 0xFFFF : kX86FlagsKept;
    uint32_t v;
    if constexpr (sizeof(T) == 2) v = x86_pop16(ctx, base);
    else v = x86_pop32(ctx, base);
    const bool on = (v & X86_IF) != 0;
    ctx.eflags = (ctx.eflags & ~(kMask & ~uint32_t(X86_IF))) | (v & kMask & ~uint32_t(X86_IF)) | 2;       // all but IF, which goes through the machine
    x86_load_flags(ctx, f);
    x86_set_interrupts(ctx, on);
}

}  // namespace nue::legacy::x86
