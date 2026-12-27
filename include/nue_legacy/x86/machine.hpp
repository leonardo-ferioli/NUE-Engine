// What leaves recompiled code, except calls: hardware by pointer, ports, privileged instructions, interrupts, faults. Whoever runs the guest derives from Machine and
// puts it in the context (x86_init). The bodies here are those of a bare Pentium III program: `cpuid` and `rdtsc` answer, the rest stops with its address.
//
// Every function may run guest code (an interrupt routine, an exception handler) and may end with a C++ exception that crosses the generated code. Before one is called
// the registers in `ctx` are current; `ctx.eip` is not, the address comes as an argument.
#pragma once
#include "nue_legacy/x86/context.h"

#include <stdexcept>
#include <string>

namespace nue::legacy::x86 {

// The guest did something the host cannot go on from. what() has the address and the reason.
struct GuestFault : std::runtime_error {
    GuestFault(uint32_t address, const std::string& why);
    uint32_t address;
};

// Codes of raise(): what the processor's fault is called in an exception record.
enum : uint32_t {
    kStatusIntegerDivideByZero = 0xC0000094, kStatusIntegerOverflow = 0xC0000095, kStatusPrivilegedInstruction = 0xC0000096, kStatusIllegalInstruction = 0xC000001D,
    kStatusAccessViolation = 0xC0000005, kStatusBreakpoint = 0x80000003, kStatusFloatInvalid = 0xC0000090,
};

class Machine {
public:
    virtual ~Machine() = default;

    // Hardware: addresses from X86_HIGH on that are not a view of memory. `bytes` is 1, 2 or 4; the value is in the low bits.
    virtual uint32_t read(X86Context& ctx, uint32_t address, uint32_t bytes);
    virtual void write(X86Context& ctx, uint32_t address, uint32_t bytes, uint32_t value);
    virtual uint32_t port_in(X86Context& ctx, uint32_t port, uint32_t bytes);
    virtual void port_out(X86Context& ctx, uint32_t port, uint32_t bytes, uint32_t value);

    virtual void cpuid(X86Context& ctx);                                          // eax in; eax ebx ecx edx out. A Coppermine Pentium III on every host
    virtual uint64_t rdtsc(X86Context& ctx);                                      // 733,333,333 per second of the host's clock

    virtual void interrupts(X86Context& ctx, bool enabled);                       // cli, sti and popfd changed IF; ctx.eflags already has it
    virtual void privileged(X86Context& ctx, uint32_t address, const char* text); // wbinvd, rdmsr, mov cr0, lgdt ...: `text` is the instruction. Returns: it did nothing.
                                                                                  // What it reads into registers is 0 already; whoever knows better writes them in ctx
    virtual void interrupt(X86Context& ctx, uint32_t address, uint32_t vector);   // int n, and int3 as vector 3. Returning goes on after it
    virtual void raise(X86Context& ctx, uint32_t address, uint32_t status);       // a fault the generated code found itself (divide by zero). Returning goes on after it
    [[noreturn]] virtual void trap(X86Context& ctx, uint32_t address, const char* why);   // code that was not translated, ud2, hlt, a jump table without the case

    // A call or a tail jump to an address that is not in the function table. ctx.esp points at the return address. Returning means that it was answered and that the
    // return address is popped.
    virtual void unknown_call(X86Context& ctx, uint32_t target);
    // Asked for with ctx.pending != 0: at backward branches, and after sti and popfd that enable interrupts. The guest may run other code here, on this host stack.
    virtual void safepoint(X86Context& ctx);
};

}  // namespace nue::legacy::x86
