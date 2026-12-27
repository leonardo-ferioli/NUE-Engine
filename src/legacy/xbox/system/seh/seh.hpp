// The kernel's part in exceptions. The handlers are the title's own (its C run time is linked into it): the kernel walks the chain of frames at fs:[0], calls
// handler(record, frame, context, dispatcher), and does what it answers. How control gets into an __except or catch block is not decided here: the handler asks for the
// unwind, which returns to it, and then jumps there itself (x86/resume.hpp).
//
//   raise.cpp         who raises: RtlRaiseException and its kin, faults of the processor, statuses of kernel functions; where to go on when a handler says so
//   dispatch.cpp      the walk that asks the handlers
//   unwind.cpp        RtlUnwind
//   context.cpp       the context record: written from the registers, and back
//   instruction.cpp   the instructions that can fault: how long, and once more with other registers
//   trace.cpp         return addresses along ebp, RtlCaptureContext
//   report.cpp        an exception that nobody takes
//   stop.cpp          KeBugCheck, RtlRip, RtlAssert
#pragma once
#include "kernel.hpp"
#include "seh/records.hpp"

#include <string>

namespace nue::legacy::xbox::system::seh {

// Of the kernel: the guest addresses of the handlers of its own frames (dispatch.cpp).
struct Handlers { uint32_t exception = 0, unwind = 0; };

struct Place { uint32_t eip, esp; };

// ---- raise.cpp
// The exception in `record` (guest address), raised by whoever called the kernel function that is running. Returns when a handler said "continue": the registers are those of
// its context, and the function returns to its caller. `context_flags`: what the context holds.
void raise(X86Context& ctx, uint32_t record, uint32_t context_flags);
// A noncontinuable exception without parameters. `because`: the record of the one that led to it.
[[noreturn]] void raise_status(X86Context& ctx, uint32_t status, uint32_t address, Place from, uint32_t because = 0, uint32_t context_flags = kContextAll);
// Bridge::on_exception: a fault of the instruction at `address`, or a status that a kernel function raises, `address` then being where it returns to.
void fault(X86Context& ctx, uint32_t address, uint32_t status);
// A kernel function is about to use memory the title named: comes back when it is there, and raises an access violation as long as it is not.
void touch(X86Context& ctx, uint32_t address, uint32_t bytes, bool write);

// ---- dispatch.cpp
// Asks the frames. Returns when one said "continue execution", with the registers of the context as it left them; esp and eip are the caller's to use.
Place deliver(X86Context& ctx, uint32_t record, Place from, uint32_t context_flags);
// Calls the handler of `frame` as the kernel does, with a frame of its own on the chain. `found`: what the handler put where `dispatcher` points.
uint32_t call_handler(X86Context& ctx, uint32_t own_handler, uint32_t record, uint32_t frame, uint32_t context, uint32_t& found);
uint32_t nested_exception(X86Context& ctx, Guest<ExceptionRecord> record, uint32_t frame, uint32_t context, Guest<uint32_t> dispatcher);
uint32_t nested_unwind(X86Context& ctx, Guest<ExceptionRecord> record, uint32_t frame, uint32_t context, Guest<uint32_t> dispatcher);

// The stack the running code is on. An interrupt routine or a DPC has the bridge's stack for them, and the frames of the thread it interrupted are not its own: the chain ends
// where they begin, as on the console, which empties fs:[0] before it calls one.
struct Stack {
    uint32_t low, high;                                     // a frame lies between them
    uint32_t thread_low, thread_high;                       // of the interrupted thread; both 0 outside of interrupts
    bool holds(uint32_t frame) const { return frame >= low && frame < high && high - frame >= sizeof(Frame) && frame % 4 == 0; }
    bool ends(uint32_t frame) const { return frame == kNoFrame || frame - thread_low < thread_high - thread_low; }
};
Stack stack_of(X86Context& ctx);
Kpcr& block_of(X86Context& ctx);
uint32_t take(X86Context& ctx, uint32_t bytes);             // room below esp, on 16 bytes; it is the new esp
void need_room(X86Context& ctx, uint32_t record);           // stops the title when the stack has none for a handler

// ---- context.cpp
void capture(const X86Context& ctx, Context& c, Place at, uint32_t flags);
Place restore(X86Context& ctx, const Context& changed, const Context& original);        // every register but esp

// ---- report.cpp
std::string hex(uint32_t v);
std::string describe(const ExceptionRecord& record);        // "exception C0000094 (divide by zero)"
[[noreturn]] void unhandled(X86Context& ctx, uint32_t record, const Context& context, const std::string& why);

// ---- the exports
void ExRaiseException(X86Context& ctx, Guest<ExceptionRecord> record);
void ExRaiseStatus(X86Context& ctx, NtStatus status);
void RtlRaiseException(X86Context& ctx, Guest<ExceptionRecord> record);
void RtlRaiseStatus(X86Context& ctx, NtStatus status);
uint32_t RtlUnwind(X86Context& ctx, uint32_t target, uint32_t place, uint32_t record, uint32_t value);
void RtlCaptureContext(X86Context& ctx, Guest<Context> context);
uint32_t RtlWalkFrameChain(X86Context& ctx, Guest<uint32_t> callers, uint32_t count, uint32_t flags);
uint16_t RtlCaptureStackBackTrace(X86Context& ctx, uint32_t skip, uint32_t count, Guest<uint32_t> trace, Guest<uint32_t> hash);
void RtlGetCallersAddress(X86Context& ctx, Guest<uint32_t> address, Guest<uint32_t> caller);
void KeBugCheck(X86Context& ctx, uint32_t code);
void KeBugCheckEx(X86Context& ctx, uint32_t code, uint32_t p1, uint32_t p2, uint32_t p3, uint32_t p4);
void RtlRip(X86Context& ctx, uint32_t name, uint32_t expression, uint32_t message);
void RtlAssert(X86Context& ctx, uint32_t expression, uint32_t file, uint32_t line, uint32_t message);

}  // namespace nue::legacy::xbox::system::seh
