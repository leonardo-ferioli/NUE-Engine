// The 64-bit ARM processor (Cortex-A57 of the Switch) as recompiled code sees it. A guest pointer is a host pointer; memory of the guest lies below 2^39.
//
// A guest function is `void f(A64Context& c)`. It returns when the guest's does: a direct call is a C++ call. What does not nest (longjmp, a C++ exception that lands in
// the middle of a function, the end of a thread) is a host exception that unwinds the host's frames as the guest's were: A64Resume and A64ThreadEnd, below. So generated
// code is compiled with exceptions, is never noexcept, and host functions keep locks and memory in objects that release themselves.
#pragma once
#include <cstddef>
#include <cstdint>

namespace nue::legacy::arm {

struct A64Context;
using A64Function = void (*)(A64Context& c);

// NoLanding: a jump into the middle of a function that no longer runs. BadStack: a function that the host called came back with another stack pointer.
enum class A64Stop : uint32_t { NoFunction, Unimplemented, Undefined, Breakpoint, SwitchMiss, BadReturn, BadCall, NoLanding, BadStack };

// The field of mrs and msr: bits 20 to 5 of the word.
enum A64Register : uint32_t {
    kTpidrEl0 = 0xDE82, kTpidrroEl0 = 0xDE83, kNzcv = 0xDA10, kFpcr = 0xDA20, kFpsr = 0xDA21, kDczidEl0 = 0xD807, kCtrEl0 = 0xD801, kCntfrqEl0 = 0xDF00, kCntpctEl0 = 0xDF01,
    kCntvctEl0 = 0xDF02,
};

// What the console answers. a64_default_host() (run.hpp) has every entry filled.
struct A64Host {
    A64Function (*find)(A64Context& c, uint64_t target);        // null: no function begins there
    void (*svc)(A64Context& c, uint32_t number);                // arguments and results as on the console: x0 to x7, w0 the result
    uint64_t (*read_register)(A64Context& c, uint32_t which);   // mrs of anything that is not a field of the context
    void (*write_register)(A64Context& c, uint32_t which, uint64_t value);
    uint64_t (*ticks)(A64Context& c);                           // cntpct_el0, cntvct_el0
    void (*yield)(A64Context& c);                               // c.attention was set: a better thread wants this core, or somebody wants the thread to stop here. The
                                                                // context is complete
    void (*spin)(A64Context& c, uint64_t address);              // once around a loop that only another thread can end
    void (*stop)(A64Context& c, A64Stop why, uint64_t address, uint64_t what);      // does not return
};

struct alignas(64) A64Context {
    uint64_t x[32];                     // 0x000  x0 to x30, and sp in x[31]. The zero register is the tool's business, never stored
    unsigned __int128 v[32];            // 0x100  lane 0 in the low bits, as ldr q leaves it
    uint8_t n, z, c, o;                 // 0x300  each 0 or 1 (o: overflow)
    uint32_t attention;                 // 0x304  read at calls through pointers, system calls and spin loops: host->yield
    uint64_t fpcr, fpsr;                // 0x308  written through a64_set_fpcr
    uint64_t tpidr, tpidrro;            // 0x318
    uint64_t exclusive_address;         // 0x328
    uint64_t exclusive_value[2];        // 0x330
    uint32_t exclusive_bytes;           // 0x340  0: no reservation
    uint32_t processor;                 // 0x344  the virtual core that the thread runs on
    const A64Host* host;                // 0x348
    void* code;                         // 0x350  the A64Code that `find` looks in (module.hpp)
    void* thread;                       // 0x358  the kernel's
    float fp_th_s[4];                   // 0x360  limits that the floating-point helpers compare results with (simd.h). Names of the header set they come from
    double fp_th_d[2];                  // 0x370
    unsigned __int128 fp_arg[3];        // 0x380
    uint64_t host_control;              // 0x3B0  the floating-point mode of the host functions on this thread. Written and read by a64_mode (run.hpp); 0 is the usual one
    uint64_t reserved;                  // 0x3B8
};
static_assert(offsetof(A64Context, v) == 0x100 && offsetof(A64Context, n) == 0x300 && offsetof(A64Context, host) == 0x348 && offsetof(A64Context, fp_arg) == 0x380 &&
              sizeof(A64Context) == 0x3C0);

// Thrown when the guest goes to an address in the middle of a function: the return point of a setjmp, the landing pad of a C++ exception. The registers in the context
// are already those of that place. The function that owns the address catches it when its own activation is meant (its stack pointer at entry is not below the
// restored one) and goes on there; the others pass it on. When it reaches a64_start, nobody waited there: a stop with NoLanding.
struct A64Resume { uint64_t target; };
// Thrown by the system call that ends a thread, caught by a64_start (run.hpp). A host function may throw it too.
struct A64ThreadEnd {};

}  // namespace nue::legacy::arm
