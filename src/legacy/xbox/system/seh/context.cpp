#include "seh/seh.hpp"

#include <cstring>

namespace nue::legacy::xbox::system::seh {
namespace {
constexpr uint32_t kFlagsOfTheTitle = 0x003E0FD7;           // EFLAGS that a context may set: not the privilege level, nested task, resume, and the bits without a meaning
constexpr uint32_t kFloat = kContextFloat | kContextExtended;
}  // namespace

void capture(const X86Context& ctx, Context& c, Place at, uint32_t flags) {
    std::memset(&c, 0, sizeof(c));
    c.ContextFlags = flags;
    if (flags & kFloat) x86::x87_fxsave(ctx, reinterpret_cast<uint8_t*>(&c.FloatSave));
    c.Edi = ctx.edi.u32;
    c.Esi = ctx.esi.u32;
    c.Ebx = ctx.ebx.u32;
    c.Edx = ctx.edx.u32;
    c.Ecx = ctx.ecx.u32;
    c.Eax = ctx.eax.u32;
    c.Ebp = ctx.ebp.u32;
    c.Eip = at.eip;
    c.Esp = at.esp;
    c.EFlags = ctx.eflags | 2;
    c.SegCs = ctx.seg[1];
    c.SegSs = ctx.seg[2];
}

// A group of registers that the context says it does not have keeps what it had.
Place restore(X86Context& ctx, const Context& changed, const Context& original) {
    const Context& i = changed.ContextFlags & kContextInteger ? changed : original;
    ctx.edi.u32 = i.Edi;
    ctx.esi.u32 = i.Esi;
    ctx.ebx.u32 = i.Ebx;
    ctx.edx.u32 = i.Edx;
    ctx.ecx.u32 = i.Ecx;
    ctx.eax.u32 = i.Eax;
    if (changed.ContextFlags & kFloat) x86::x87_fxrstor(ctx, reinterpret_cast<const uint8_t*>(&changed.FloatSave));
    const Context& c = changed.ContextFlags & kContextControl ? changed : original;
    ctx.ebp.u32 = c.Ebp;
    ctx.eflags = (c.EFlags & kFlagsOfTheTitle) | 2;
    return {c.Eip, c.Esp};
}

}  // namespace nue::legacy::xbox::system::seh
