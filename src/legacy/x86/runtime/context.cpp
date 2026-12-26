#include "nue_legacy/x86/machine.hpp"

#include <cstring>

namespace nue::legacy::x86 {

void x86_init(X86Context& ctx, uint8_t* base, const FunctionTable& functions, Machine& machine) {
    ctx.pending.store(0, std::memory_order_relaxed);
    for (X86Reg& r : ctx.r) r.slot = 0;
    ctx.eflags = X86_IF | 2;
    ctx.eip = ctx.fs_base = ctx.gs_base = 0;
    ctx.mxcsr = 0x1F80;
    ctx.fcw = 0x027F;
    ctx.fsw = 0;
    ctx.ftop = 0;
    ctx.fempty = 0xFF;
    ctx.fint = ctx.fmmx = 0;
    for (uint16_t& s : ctx.seg) s = 0;
    for (uint32_t& s : ctx.spare) s = 0;
    for (X87Reg& r : ctx.st) { r.d = 0; r.mm = 0; }
    for (X86Xmm& x : ctx.xmm) x.q[0] = x.q[1] = 0;
    ctx.functions = &functions;
    ctx.machine = &machine;
    ctx.base = base;
    ctx.thread = nullptr;
    ctx.setjmps = nullptr;
    for (uint64_t& s : ctx.spare2) s = 0;
}

}  // namespace nue::legacy::x86
