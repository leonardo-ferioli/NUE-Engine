// A breakpoint in the title's own code is an instruction, which the bridge gives to seh/ (int3). These are functions around one: the exception is the same, and a handler may
// say "continue", which a status that a kernel function raises does not allow. The title then goes on behind its call.
#include "dbg/dbg.hpp"
#include "seh/seh.hpp"

namespace nue::legacy::xbox::system::dbg {
namespace {

void break_here(X86Context& ctx) {
    Kernel& k = Kernel::of(ctx);
    // The record lies in the pool and not on the stack, where raise() looks for the return address. A handler that takes the exception leaves this function as a C++ exception.
    struct Record {
        Kernel& k;
        uint32_t address = k.allocate(sizeof(seh::ExceptionRecord));
        ~Record() { k.free(address); }
    } record{k};
    *k.ptr<seh::ExceptionRecord>(record.address) = {seh::kBreakpoint, 0, 0, 0, 3, {0, ctx.ecx.u32, ctx.edx.u32}};
    seh::raise(ctx, record.address, seh::kContextAll);
}

void DbgBreakPoint(X86Context& ctx) { break_here(ctx); }
void DbgBreakPointWithStatus(X86Context& ctx, uint32_t status) {
    ctx.eax.u32 = status;                                           // where a debugger reads it
    break_here(ctx);
}
}  // namespace

void add_breakpoints(Exports& e) {
    NUE_XBOX_EXPORT(e, DbgBreakPoint);
    NUE_XBOX_EXPORT(e, DbgBreakPointWithStatus);
}

}  // namespace nue::legacy::xbox::system::dbg
