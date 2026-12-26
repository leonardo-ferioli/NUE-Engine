// Running recompiled 64-bit code from the host's side.
#pragma once
#include "nue_legacy/arm/a64/module.hpp"

namespace nue::legacy::arm {

// See A64Host. A console copies it and changes what it answers itself.
const A64Host& a64_default_host();
const char* a64_stop_name(A64Stop why);
void a64_clear(A64Context& c, const A64Host& host, A64Code& code);          // a new thread: everything 0, floating point as the console starts it

// Where a guest function that the host called returns to. No image has it.
inline constexpr uint64_t kA64HostAddress = 0x7FFFFFFFF0;

// The first function of a thread. Returns when it does, or when the thread ended by a system call (then false).
bool a64_start(A64Context& c, uint64_t entry);
// A guest function from inside a host function: the registers for its arguments are set (abi.hpp does that). x19 to x30, sp and d8 to d15 are as before afterwards.
void a64_enter(A64Context& c, uint64_t function);

// c.fpcr = value & what the processor keeps, and the host's flush-to-zero mode with it. Host code that the guest calls runs in the host's own mode (abi.hpp).
void a64_set_fpcr(A64Context& c, uint64_t value);

// What generated code uses through code.h.
void a64_go(A64Context& c, uint64_t target);            // to a function; to a resume point by throwing A64Resume; else host->stop(NoFunction)

}  // namespace nue::legacy::arm
