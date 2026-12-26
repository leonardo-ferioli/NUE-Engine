// Helpers of generated code: the x87 unit on doubles: stack, precision and rounding control, compares, integer loads and stores, 80-bit loads and stores,
// transcendentals. The generated code calls these by name and never touches ctx.st itself, so that the model can change behind them.
#pragma once
#include "nue_legacy/x86/memory.h"
#include "nue_legacy/x86/ops_arith.h"

namespace nue::legacy::x86 {

X86_INLINE unsigned x87_index(const X86Context& ctx, unsigned i) { return (ctx.ftop + i) & 7; }
X86_INLINE double x87_get(const X86Context& ctx, unsigned i) { return ctx.st[x87_index(ctx, i)].d; }
X86_INLINE void x87_set(X86Context& ctx, unsigned i, double v) {
    const unsigned n = x87_index(ctx, i);
    ctx.st[n].d = v;
    ctx.fint = uint8_t(ctx.fint & ~(1u << n));
}
X86_INLINE void x87_push(X86Context& ctx, double v) {
    ctx.ftop = uint8_t((ctx.ftop - 1) & 7);
    ctx.fempty = uint8_t(ctx.fempty & ~(1u << ctx.ftop));
    ctx.fmmx = 0;
    x87_set(ctx, 0, v);
}
X86_INLINE void x87_pop(X86Context& ctx) {
    ctx.fempty = uint8_t(ctx.fempty | 1u << ctx.ftop);
    ctx.ftop = uint8_t((ctx.ftop + 1) & 7);
}

}  // namespace nue::legacy::x86
