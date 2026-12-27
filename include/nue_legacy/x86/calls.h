// How recompiled code calls: a direct call is a host call after the return address was pushed on the guest's stack; everything else goes through the table.
#pragma once
#include "nue_legacy/x86/function_table.hpp"
#include "nue_legacy/x86/memory.h"

namespace nue::legacy::x86 {

// The target is a place to resume at (throws X86Resume, resume.hpp) or not in the table (Machine::unknown_call).
void x86_call_slow(X86Context& ctx, uint8_t* base, uint32_t target);
void x86_safepoint_slow(X86Context& ctx, uint8_t* base);

// A call or a tail jump to an address. The return address is already on the guest's stack.
X86_INLINE void x86_call(X86Context& ctx, uint8_t* base, uint32_t target) {
    const FunctionTable::Entry* e = ctx.functions->find(target);
    if (e && e->kind == kFunctionPlain) [[likely]] return e->function(ctx, base);
    x86_call_slow(ctx, base, target);
}

// `push eax; ret`: a jump when a function begins at that address, and otherwise a return whose address the function had moved (an alloca probe, a prologue helper); then
// it does nothing. The address is popped already, and the generated function returns after this. An address that is neither is an unknown call.
void x86_return_to(X86Context& ctx, uint8_t* base, uint32_t target);

}  // namespace nue::legacy::x86
