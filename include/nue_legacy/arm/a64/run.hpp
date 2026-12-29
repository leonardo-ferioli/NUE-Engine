// Running recompiled 64-bit code from the host's side.
#pragma once
#include "nue_legacy/arm/a64/module.hpp"

namespace nue::legacy::arm {

// See A64Host. A console copies it and changes what it answers itself.
const A64Host& a64_default_host();
const char* a64_stop_name(A64Stop why);
// A new thread: everything 0, floating point as the console starts it. Until a64_start its host functions run in the mode that the caller has now.
void a64_clear(A64Context& c, const A64Host& host, A64Code& code);

// Where a guest function that the host called returns to. No image has it.
inline constexpr uint64_t kA64HostAddress = 0x7FFFFFFFF0;

// The first function of a thread. Returns when it does, or when the thread ended by a system call (then false). The host functions of the thread run in the floating-point
// mode that the host's thread has now.
bool a64_start(A64Context& c, uint64_t entry);
// A guest function from inside a host function: the registers for its arguments are set (abi.hpp does that). x19 to x30, sp and d8 to d15 are as before afterwards. An
// A64Resume or A64ThreadEnd of the guest passes through; then the registers are the guest's and nothing is put back.
void a64_enter(A64Context& c, uint64_t function);

// c.fpcr = value & what the processor keeps, and the host's flush-to-zero mode with it: the guest goes on in it at once. Host code that the guest calls runs in the host's
// own mode (A64HostMode, abi.hpp).
void a64_set_fpcr(A64Context& c, uint64_t value);

// What generated code uses through code.h: to a function; to a resume point by throwing A64Resume; else host->stop(NoFunction). A function that is reached this way takes the
// place of a64_go on the host's stack, so a chain of jumps does not grow it.
void a64_go(A64Context& c, uint64_t target);

// For the text of a stop: the guest's registers, and where its waiting functions were called from, by the chain of frame records that x29 begins. All of that memory may be
// gone or wrong; it is looked at in a way that cannot fault.
std::string a64_backtrace(const A64Context& c, uint32_t most = 24);

// The floating-point mode of the processor that this runs on: mxcsr or fpcr, without the bits that only say what happened.
//
// While guest code runs, the processor rounds to nearest, stops at nothing, and flushes small numbers to zero when the guest's FPCR.FZ says so: float.h and simd.h count on
// it, and compute every other rounding mode themselves. While a host function runs, the mode is the one that its thread had before the guest began.
namespace a64_mode {
#if defined(__x86_64__) || defined(_M_X64)
inline constexpr uint64_t kUsual = 0x1F80, kFlush = 0x8040, kHappened = 0x3F;           // kFlush: small results are zero, and small operands
inline uint64_t now() { uint32_t v; __asm__ volatile("stmxcsr %0" : "=m"(v)); return v & ~kHappened; }
inline void set(uint64_t v) { const uint32_t w = uint32_t(v); __asm__ volatile("ldmxcsr %0" : : "m"(w) : "memory"); }
#else
inline constexpr uint64_t kUsual = 0, kFlush = 1 << 24;
inline uint64_t now() { uint64_t v; __asm__ volatile("mrs %0, fpcr" : "=r"(v)); return v; }
inline void set(uint64_t v) { __asm__ volatile("msr fpcr, %0" : : "r"(v) : "memory"); }
#endif
// "memory" above: what is loaded behind set() is loaded there, and what is stored before it is stored. Arithmetic on such values stays on its side.
inline uint64_t guest(const A64Context& c) { return kUsual | (c.fpcr >> 24 & 1 ? kFlush : 0); }
inline uint64_t host(const A64Context& c) { return c.host_control ^ kUsual; }           // so a context of zeros says the usual mode
inline void set_host(A64Context& c, uint64_t v) { c.host_control = v ^ kUsual; }
}  // namespace a64_mode

}  // namespace nue::legacy::arm
