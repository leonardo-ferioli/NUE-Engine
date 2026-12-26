#include "nue_legacy/x86/machine.hpp"

#include "nue_legacy/x86/calls.h"
#include "nue_legacy/x86/host_call.hpp"

#include "nue/core.h"

#include <cstdio>

namespace nue::legacy::x86 {
namespace {
std::string at(uint32_t address, const std::string& why) {
    char text[32];
    std::snprintf(text, sizeof(text), "%08X: ", unsigned(address));
    return text + why;
}
std::string hex(uint32_t v) {
    char text[16];
    std::snprintf(text, sizeof(text), "%08X", unsigned(v));
    return text;
}
// Where a host function or the machine was called from: the return address on the guest's stack.
uint32_t caller(const X86Context& ctx) { return ctx.esp.u32 ? x86_ram_load<uint32_t>(ctx.base, ctx.esp.u32) : 0; }
}  // namespace

GuestFault::GuestFault(uint32_t a, const std::string& why) : std::runtime_error(at(a, why)), address(a) {}

uint32_t Machine::read(X86Context& ctx, uint32_t address, uint32_t bytes) { throw GuestFault(ctx.eip, "reads " + std::to_string(bytes) + " bytes of hardware at " + hex(address)); }
void Machine::write(X86Context& ctx, uint32_t address, uint32_t bytes, uint32_t value) {
    throw GuestFault(ctx.eip, "writes " + hex(value) + " (" + std::to_string(bytes) + " bytes) to hardware at " + hex(address));
}
uint32_t Machine::port_in(X86Context&, uint32_t, uint32_t) { return 0; }
void Machine::port_out(X86Context&, uint32_t, uint32_t, uint32_t) {}

// Family 6, model 8, stepping 10, 128 KiB of second level cache: FPU VME DE PSE TSC MSR PAE MCE CX8 SEP MTRR PGE MCA CMOV PAT PSE36 MMX FXSR SSE. No SSE2, whatever
// the host has: titles choose code by these bits.
void Machine::cpuid(X86Context& ctx) {
    uint32_t a = 0x03020101, b = 0, c = 0, d = 0x0C040841;
    if (ctx.eax.u32 == 0) { a = 2; b = 0x756E6547; c = 0x6C65746E; d = 0x49656E69; }
    if (ctx.eax.u32 == 1) { a = 0x0000068A; b = c = 0; d = 0x0383F9FF; }
    ctx.eax.u32 = a; ctx.ebx.u32 = b; ctx.ecx.u32 = c; ctx.edx.u32 = d;
}
uint64_t Machine::rdtsc(X86Context&) {
    const uint64_t ns = uint64_t(nue_time_ns());
    return ns / 15 * 11 + ns % 15 * 11 / 15;                  // 733,333,333.3 per second: ns * 11 / 15 without the overflow
}

void Machine::interrupts(X86Context&, bool) {}
void Machine::privileged(X86Context&, uint32_t, const char*) {}
void Machine::interrupt(X86Context&, uint32_t address, uint32_t vector) { throw GuestFault(address, "int " + std::to_string(vector)); }
void Machine::raise(X86Context&, uint32_t address, uint32_t status) { throw GuestFault(address, "exception " + hex(status)); }
void Machine::trap(X86Context& ctx, uint32_t address, const char* why) { ctx.eip = address; throw GuestFault(address, why); }
void Machine::unknown_call(X86Context& ctx, uint32_t target) { throw GuestFault(target, "nothing is known at this address (called from " + hex(caller(ctx)) + ")"); }
void Machine::safepoint(X86Context& ctx) { ctx.pending.store(0, std::memory_order_relaxed); }

void x86_safepoint_slow(X86Context& ctx, uint8_t*) { ctx.machine->safepoint(ctx); }

uint32_t call_guest(X86Context& ctx, uint32_t target, const uint32_t* arguments, uint32_t count) {
    const uint32_t esp = ctx.esp.u32;
    for (uint32_t i = count; i-- > 0;) x86_push32(ctx, ctx.base, arguments[i]);
    x86_push32(ctx, ctx.base, kReturnToHost);
    x86_call(ctx, ctx.base, target);
    ctx.esp.u32 = esp;                                        // whoever removes the arguments, and in whatever order the calls ended
    return ctx.eax.u32;
}
uint32_t call_guest(X86Context& ctx, uint32_t target, std::initializer_list<uint32_t> arguments) { return call_guest(ctx, target, arguments.begin(), uint32_t(arguments.size())); }

}  // namespace nue::legacy::x86
