#include "seh/instruction.hpp"
#include "seh/seh.hpp"

namespace nue::legacy::xbox::system::seh {
namespace {

constexpr uint32_t kMostTries = 1000;                       // of an instruction that faults again each time: the console would do it for ever

// A handler wants the title to go on somewhere else than where it was raised. The recompiler has an entry for the places that exception tables and setjmp name; any other
// place lies in the middle of a translated function, and no host code begins there.
[[noreturn]] void go_on_at(X86Context& ctx, Place to, uint32_t record) {
    const x86::FunctionTable::Entry* e = ctx.functions->find(to.eip);
    if (e && e->kind == x86::kFunctionResume) {
        ctx.esp.u32 = to.esp;
        x86::x86_call(ctx, ctx.base, to.eip);               // throws X86Resume to the function that has the place
    }
    const ExceptionRecord& r = *Kernel::of(ctx).ptr<ExceptionRecord>(record);
    throw x86::GuestFault(to.eip, "a handler of " + describe(r) + " at " + hex(r.Address) + " says to go on here, in the middle of a function");
}

// `eip`: the title's own address, of the call of the kernel function.
void access_violation(X86Context& ctx, uint32_t eip, uint32_t address, bool write) {
    const uint32_t esp = ctx.esp.u32, record = take(ctx, sizeof(ExceptionRecord));
    *Kernel::of(ctx).ptr<ExceptionRecord>(record) = {kAccessViolation, 0, 0, eip, 2, {write ? 1u : 0u, address}};
    const Place to = deliver(ctx, record, {eip, esp}, kContextAll);
    if (to.eip != eip) go_on_at(ctx, to, record);
    ctx.esp.u32 = to.esp;
}

uint32_t return_address(X86Context& ctx) { return *Kernel::of(ctx).ptr<uint32_t>(ctx.esp.u32); }

// What the processor's own faults say beside their code, as the kernel of Windows has it.
ExceptionRecord record_of(const X86Context& ctx, const Instruction& i, uint32_t status, uint32_t address) {
    ExceptionRecord r = {status, 0, 0, address, 0, {}};
    if (status == kAccessViolation) { r.Parameters = 2; r.Information[1] = i.address; }
    else if (status == kBreakpoint) { r.Parameters = 3; r.Information[1] = ctx.ecx.u32; r.Information[2] = ctx.edx.u32; }
    else if (status >= kFloatDenormal && status <= kFloatUnderflow) r.Parameters = 1;
    return r;
}
}  // namespace

void raise(X86Context& ctx, uint32_t record, uint32_t context_flags) {
    Kernel& k = Kernel::of(ctx);
    touch(ctx, record, offsetof(ExceptionRecord, Information), true);
    const uint32_t esp = ctx.esp.u32, back = return_address(ctx);
    k.ptr<ExceptionRecord>(record)->Address = back;
    const Place to = deliver(ctx, record, {back, esp + 8}, context_flags);      // as if the function had returned already
    if (to.eip != back) go_on_at(ctx, to, record);
    ctx.esp.u32 = to.esp - 8;
}
void raise_status(X86Context& ctx, uint32_t status, uint32_t address, Place from, uint32_t because, uint32_t context_flags) {
    const uint32_t record = take(ctx, sizeof(ExceptionRecord));
    *Kernel::of(ctx).ptr<ExceptionRecord>(record) = {status, kNoncontinuable, because, address, 0, {}};
    deliver(ctx, record, from, context_flags);
    throw x86::GuestFault(address, "the title went on after a noncontinuable exception");      // the walk does not allow it
}

void fault(X86Context& ctx, uint32_t address, uint32_t status) {
    Kernel& k = Kernel::of(ctx);
    Instruction i = read_instruction(ctx, address);
    if (const uint32_t own = fault_of(i, status)) status = own;
    else if (status == kAccessViolation) return access_violation(ctx, address, 0, false);       // a kernel function found a null pointer
    else raise_status(ctx, status, address, {address, ctx.esp.u32});                            // it called ExRaiseStatus

    const uint32_t behind = address + i.bytes;
    const bool passed = i.opcode == 0xCE || i.opcode == 0xF1;                   // these tell when they are done; the others can be tried again
    for (uint32_t n = 0; n < kMostTries; ++n) {
        const uint32_t esp = ctx.esp.u32, record = take(ctx, sizeof(ExceptionRecord));
        *k.ptr<ExceptionRecord>(record) = record_of(ctx, i, status, address);
        const Place to = deliver(ctx, record, {passed ? behind : address, esp}, kContextAll);
        if (to.eip != address && to.eip != behind) go_on_at(ctx, to, record);
        ctx.esp.u32 = to.esp;
        if (to.eip == behind) return;                                           // where the translated code goes on
        i = read_instruction(ctx, address);                                     // its operand may lie elsewhere now
        status = repeat(ctx, i);
        if (!status) return;
    }
    throw x86::GuestFault(address, describe(record_of(ctx, i, status, address)) + ": a handler says to try again, and nothing changes");
}

void touch(X86Context& ctx, uint32_t address, uint32_t bytes, bool write) {
    for (uint32_t n = 0; !Kernel::of(ctx).memory().mapped(address, bytes); ++n) {
        if (n == kMostTries) throw x86::GuestFault(return_address(ctx), "a kernel function was given " + hex(address) + ", where no memory is, and a handler says to try again");
        access_violation(ctx, return_address(ctx), address, write);
    }
}

// ---- exports
void RtlRaiseException(X86Context& ctx, Guest<ExceptionRecord> record) { raise(ctx, record.address, kContextAll); }
void ExRaiseException(X86Context& ctx, Guest<ExceptionRecord> record) { raise(ctx, record.address, kContextFull); }
void RtlRaiseStatus(X86Context& ctx, NtStatus status) {
    const uint32_t back = return_address(ctx);
    raise_status(ctx, uint32_t(status), back, {back, ctx.esp.u32 + 8});
}
void ExRaiseStatus(X86Context& ctx, NtStatus status) {
    const uint32_t back = return_address(ctx);
    raise_status(ctx, uint32_t(status), back, {back, ctx.esp.u32 + 8}, 0, kContextFull);
}

}  // namespace nue::legacy::xbox::system::seh
