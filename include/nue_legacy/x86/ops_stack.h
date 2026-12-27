// Helpers of generated code: pushad popad enter. T is uint32_t, or uint16_t with the prefix 66 (pusha, popa): the elements get smaller, esp stays 32 bits wide.
#pragma once
#include "nue_legacy/x86/memory.h"

namespace nue::legacy::x86 {

// eax ecx edx ebx esp ebp esi edi, the order of their numbers; esp as it was before.
template <class T> X86_INLINE void x86_pusha(X86Context& ctx, uint8_t* base) {
    const uint32_t esp = ctx.esp.u32;
    for (uint32_t n = 0; n < 8; ++n) x86_ram_store<T>(base, esp - (n + 1) * uint32_t(sizeof(T)), T(ctx.r[n].u32));
    ctx.esp.u32 = esp - 8 * uint32_t(sizeof(T));
}
template <class T> X86_INLINE void x86_popa(X86Context& ctx, uint8_t* base) {
    const uint32_t esp = ctx.esp.u32;
    for (uint32_t n = 0; n < 8; ++n) {
        const uint32_t to = 7 - n;
        if (to == X86_ESP) continue;                              // its place is skipped
        const T v = x86_ram_load<T>(base, esp + n * uint32_t(sizeof(T)));
        if constexpr (sizeof(T) == 2) ctx.r[to].u16 = v;
        else ctx.r[to].u32 = v;
    }
    ctx.esp.u32 = esp + 8 * uint32_t(sizeof(T));
}

template <class T> X86_INLINE void x86_push(X86Context& ctx, uint8_t* base, T v) {
    ctx.esp.u32 -= uint32_t(sizeof(T));
    x86_ram_store<T>(base, ctx.esp.u32, v);
}
// `level` above 0 copies the frame pointers of the enclosing functions (Pascal's nested procedures).
template <class T> X86_INLINE void x86_enter(X86Context& ctx, uint8_t* base, uint32_t bytes, uint32_t level) {
    x86_push<T>(ctx, base, T(ctx.ebp.u32));
    const uint32_t frame = ctx.esp.u32;
    if (level) {
        for (uint32_t n = 1; n < level; ++n) {
            ctx.ebp.u32 -= uint32_t(sizeof(T));
            x86_push<T>(ctx, base, x86_ram_load<T>(base, ctx.ebp.u32));
        }
        x86_push<T>(ctx, base, T(frame));
    }
    if constexpr (sizeof(T) == 2) ctx.ebp.u16 = uint16_t(frame);
    else ctx.ebp.u32 = frame;
    ctx.esp.u32 -= bytes;
}

}  // namespace nue::legacy::x86
