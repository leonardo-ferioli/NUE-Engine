#include "exceptions/frame.hpp"
#include "process/functions.hpp"
#include "process/log.hpp"

#include <cstring>
#include <iterator>
#include <string>

namespace nue::legacy::ps4::system::exceptions {
namespace {

struct alignas(64) Frame { UserContext context; SignalInfo info; };

constexpr struct { uint64_t MachineContext::* field; unsigned number; } kRegisters[] = {
    {&MachineContext::rdi, RDI}, {&MachineContext::rsi, RSI}, {&MachineContext::rdx, RDX}, {&MachineContext::rcx, RCX}, {&MachineContext::r8, R8},
    {&MachineContext::r9, R9}, {&MachineContext::rax, RAX}, {&MachineContext::rbx, RBX}, {&MachineContext::rbp, RBP}, {&MachineContext::r10, R10},
    {&MachineContext::r11, R11}, {&MachineContext::r12, R12}, {&MachineContext::r13, R13}, {&MachineContext::r14, R14}, {&MachineContext::r15, R15},
};

// The thread is inside of a function of the system that the title has called. Its context is that of the moment after this call: the title's own stack begins at rsp, and rip is
// where it goes on. A collector that looks for references from rsp upwards, and in the registers, finds all of them; an unwinder starts in a function it knows.
struct Place { uint64_t rip = 0, rsp = 0; };
Place place_of(const X64Context& c) {
    const uint64_t top = c.r[RSP];
    if (top == current_thread().stack_high) return {0, top};                // a thread of the host, outside of the title's code
    return {x64_load_plain<uint64_t>(top), top + 8};
}

void write(MachineContext& m, const X64Context& c, const Place& place, bool own_stack) {
    m.on_stack = own_stack;
    for (const auto& r : kRegisters) m.*r.field = c.r[r.number];
    m.fs = 0x13; m.gs = 0x1B; m.es = m.ds = 0x3B; m.cs = 0x43; m.ss = 0x3B;        // the selectors of a 64-bit process of FreeBSD
    m.flags = 7;                                                            // the selectors, the bases and the upper halves are valid
    m.rip = place.rip;
    m.rsp = place.rsp;
    m.rflags = x64_flags_word(c);
    m.bytes = sizeof m;
    m.float_format = 0x10002;                                               // fxsave's
    m.float_owner = 0x20001;                                                // from the processor
    m.fs_base = c.fs_base;
    m.gs_base = c.gs_base;
    X64Context all = c;                                                     // edx:eax say which parts xsave writes
    all.r[RAX] = 7;
    all.r[RDX] = 0;
    x64_xsave(all, reinterpret_cast<uint64_t>(m.float_state));
}

void read(X64Context& c, const MachineContext& m) {
    c.r[RAX] = 7;
    c.r[RDX] = 0;
    x64_xrstor(c, reinterpret_cast<uint64_t>(m.float_state), m.rip);
    for (const auto& r : kRegisters) c.r[r.number] = m.*r.field;
    x64_set_flags_word(c, m.rflags);
}

}  // namespace

SignalSet run_handler(X64Context& c, const Delivery& d) {
    const X64Context before = c;
    const Place place = place_of(c);
    const uint64_t top = d.own_stack ? d.stack.address + d.stack.bytes : c.r[RSP] - 128;           // below what a leaf function keeps under its stack pointer
    const uint64_t where = (top - sizeof(Frame)) & ~uint64_t(alignof(Frame) - 1);
    Frame& frame = *reinterpret_cast<Frame*>(static_cast<uintptr_t>(where));
    std::memset(static_cast<void*>(&frame), 0, sizeof frame);
    frame.context.blocked = d.blocked;
    frame.context.stack = d.stack;
    write(frame.context.machine, c, place, d.own_stack);
    frame.info.signal = d.signal;
    frame.info.code = d.arrival.code;
    frame.info.process = process::kProcessId;
    frame.info.user = 1;
    frame.info.value = d.arrival.value;

    c.r[RSP] = where;
    c.df = 0;
    const uint64_t handler = d.handling.action.handler;
    if (d.handling.console) call_guest(c, handler, d.signal, &frame.context);
    else if (d.handling.action.flags & kWithInfo) call_guest(c, handler, d.signal, &frame.info, &frame.context);
    else call_guest(c, handler, d.signal, d.arrival.code, &frame.context);

    c = before;
    const MachineContext& m = frame.context.machine;
    read(c, m);
    if (m.rip != place.rip || m.rsp != place.rsp)
        process::log_once("the handler of signal " + std::to_string(d.signal) + " changes where its thread goes on: it goes on where it was");
    return without_the_two(frame.context.blocked);
}

}  // namespace nue::legacy::ps4::system::exceptions
