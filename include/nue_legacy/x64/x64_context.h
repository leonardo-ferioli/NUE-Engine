// The processor state of code recompiled from x86-64 by nue_x64_recomp, and everything the generated C++ is written against. Generated code includes this file
// first and nothing else of NUE; the include path holds include/nue_legacy/x64, so it is `#include "x64_context.h"`.
//
// The layout is the one the Xbox One layer checks (NUE_XONE_CHECK_CONTEXT in nue_legacy/xone/bridge.hpp): r at 0, v at 128, cf at 640, mxcsr at 648, gs_base at 656.
// A file that also includes headers of that layer includes this one before them: X64_INLINE being defined is what makes nue_legacy/xone/x64_state.h leave its
// own declarations out. What PlayStation 4 code needs (fs_base, the x87 unit, the direction flag) sits in what was padding, or after byte 672.
//
//   a guest function            void f(X64Context& c)                              X64_FUNC(name)
//   a guest pointer             an address in c.r[] or in memory; X64_MEM(a) is the host pointer for it (x64_memory.h)
//   a call inside the image     x64_push64(c, return address); callee(c);          the return address is really on the guest stack
//   a call through an address   x64_push64(c, return address); x64_call(c, target) the host program gives x64_call: the console's bridge
//   a return                    c.r[4] += 8; return;
//   a jump to another function  X64_TAIL(other(c));                                a loop across functions does not grow the host's stack
//
// The pieces, one header per family of instructions, each written with the emitter of that family (src/legacy/x64/recomp/emit_<family>.cpp): x64_memory.h (loads,
// stores, the stack), x64_flags.h (integer arithmetic and its flags), x64_bits.h (shifts, bit tests and counts), x64_string.h (rep movs and the like), x64_atomic.h
// (lock prefix), x64_sse_scalar.h, x64_sse_packed.h, x64_avx.h, x64_x87.h, x64_mmx.h, x64_system.h (cpuid, traps, AES and the odd ones).
// docs: src/legacy/x64/README.md.
#ifndef NUE_LEGACY_X64_CONTEXT_H
#define NUE_LEGACY_X64_CONTEXT_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#if defined(_MSC_VER) && !defined(__clang__)
#define X64_INLINE __forceinline
#define X64_RESTRICT __restrict
#else
#define X64_INLINE inline __attribute__((always_inline))
#define X64_RESTRICT __restrict
#endif

#if !defined(X64_NO_SHORT_TYPES)      // the host program of the Xbox One tests writes u64 and u32
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
#endif

// ---------------------------------------------------------------------------------------------------- state
union alignas(32) V256 {             // ymm; xmm is the low 16 bytes
    uint8_t b[32]; int8_t sb[32]; uint16_t w[16]; int16_t sw[16]; uint32_t u[8]; int32_t s[8]; uint64_t q[4]; int64_t sq[4]; float f[8]; double d[4];
};

// One physical register of the x87 unit, which MMX shares. x64_x87.h says what the bytes mean; the context only gives them room for the 80-bit format.
union X64St {
    double d;                        // the value, in the model that keeps doubles
    uint64_t mm;                     // the MMX register
    uint8_t b[16];
};

struct X64Context {
    uint64_t r[16];                  //   0  rax rcx rdx rbx rsp rbp rsi rdi r8..r15: the processor's own numbering
    V256 v[16];                      // 128  ymm0..15
    uint8_t cf, zf, sf, of, pf, af;  // 640  0 or 1 each
    uint8_t df;                      // 646  direction flag: 0 up, 1 down
    uint8_t reserved0;
    uint32_t mxcsr;                  // 648  0x1F80 on Xbox One, 0x9FC0 on PlayStation 4 when a thread starts
    uint16_t fcw;                    // 652  x87 control word. 0: not set yet; the run time puts the dialect's default (x64::enter)
    uint16_t fsw;                    // 654  x87 status word without the top of the stack, which is `ftop`
    uint64_t gs_base;                // 656  the thread block of Windows code (TEB)
    uint64_t fs_base;                // 664  the thread pointer of System V code (the TCB of PlayStation 4)
    X64St st[8];                     // 672  physical registers: st(i) is st[(ftop + i) & 7]
    uint8_t ftop;                    // 800
    uint8_t ftag;                    // 801  bit i: st[i] holds a value
    uint8_t reserved1[6];
    uint64_t pause_streak;           // 808  `pause` instructions in a row, for the run time's spin throttle
    void* owner;                     // 816  the console's own object for this thread or fiber; the recompiler never touches it
    void* calls;                     // 824  Windows code: the calls of the host into the title that are running, innermost first (runtime/unwind_msvc.hpp)
};

typedef void X64Function(X64Context&);
struct X64Entry { uint32_t rva; X64Function* function; };

// What the generated code of one image exports as `<name>_module`. `functions` is sorted by rva.
struct X64Module {
    const X64Entry* functions;
    const uint32_t* function_count;
    uint64_t* image;                 // `<name>_image`: the loader writes the address the image was loaded at
    const char* name;
};

static_assert(offsetof(X64Context, r) == 0 && offsetof(X64Context, v) == 128 && offsetof(X64Context, cf) == 640 && offsetof(X64Context, df) == 646, "X64Context: registers and flags");
static_assert(offsetof(X64Context, mxcsr) == 648 && offsetof(X64Context, fcw) == 652 && offsetof(X64Context, fsw) == 654, "X64Context: control words");
static_assert(offsetof(X64Context, gs_base) == 656 && offsetof(X64Context, fs_base) == 664 && offsetof(X64Context, st) == 672, "X64Context: segment bases");
static_assert(offsetof(X64Context, ftop) == 800 && offsetof(X64Context, pause_streak) == 808 && offsetof(X64Context, owner) == 816, "X64Context: x87 and run time");
static_assert(sizeof(X64Context) == 832 && alignof(X64Context) == 32, "X64Context: size");

// Register numbers, for code that reads better with names: c.r[X64_RSP].
enum X64Register : unsigned {
    X64_RAX, X64_RCX, X64_RDX, X64_RBX, X64_RSP, X64_RBP, X64_RSI, X64_RDI, X64_R8, X64_R9, X64_R10, X64_R11, X64_R12, X64_R13, X64_R14, X64_R15
};

// Writes to a part of a general register. 32 bits clear the upper half (the emitter writes `c.r[n] = uint32_t(...)`); 16 and 8 leave the rest alone.
X64_INLINE void x64_set16(uint64_t& r, uint16_t v) { r = (r & ~uint64_t(0xFFFF)) | v; }
X64_INLINE void x64_set8(uint64_t& r, uint8_t v) { r = (r & ~uint64_t(0xFF)) | v; }                                      // al cl dl bl spl bpl sil dil r8b...
X64_INLINE void x64_set8h(uint64_t& r, uint8_t v) { r = (r & ~uint64_t(0xFF00)) | uint64_t(v) << 8; }                    // ah ch dh bh

// ---------------------------------------------------------------------------------------------------- generated functions
#ifndef X64_FUNC
#define X64_FUNC(name) void name(X64Context& X64_RESTRICT c)
#endif
#ifndef X64_EXTERN_FUNC
#define X64_EXTERN_FUNC(name) void name(X64Context& c)
#endif
// `return callee(c)` that is sure to give the host frame back. Not inside a try block: a function with resume points returns the ordinary way.
#ifndef X64_TAIL
#if defined(__clang__)
#define X64_TAIL(call) [[clang::musttail]] return call
#else
#define X64_TAIL(call) return call
#endif
#endif

// ---------------------------------------------------------------------------------------------------- given by the host program
// The console's layer has a body for each: `void x64_call(X64Context& c, uint64_t t) { nue::legacy::x64::call(c, t); }` and so on. docs: src/legacy/x64/README.md.
void x64_call(X64Context& c, uint64_t target);                                   // a call or jump through an address: a recompiled function, or a host function
[[noreturn]] void x64_trap(X64Context& c, uint64_t address, const char* why);    // int3, ud2, an instruction that was not translated
void x64_cpuid(X64Context& c);                                                   // eax and ecx in, eax ebx ecx edx out
uint64_t x64_rdtsc();                                                            // in the console's own units
void x64_syscall(X64Context& c);                                                 // the `syscall` instruction (System V dialect only): number in rax
[[noreturn]] void x64_unhandled(X64Context& c, uint32_t code, const char* type, const char* why);   // an exception of the title that nobody caught

// ---------------------------------------------------------------------------------------------------- given by the run time (nue::legacy_x64)
// A transfer that leaves a function sideways: thrown as a C++ exception through the host frames, caught by the function whose frame owns it. A function that has
// resume points (landing pads, catch continuations, the return of setjmp) is generated with the catch; the others cost nothing. Who owns it: guest stacks grow
// down and host frames nest the same way, so going outwards it is the first function whose entry rsp is not below `frame`.
struct X64Resume {
    uint64_t target;                 // address to continue at; 0, only in Windows code: x64_land says where
    uint64_t frame;                  // the stack pointer there
};
// Guest code that moved the stack pointer to another frame and now returns or jumps to `target` (its unwinder, longjmp): continues there with the registers as
// they are in `c`. Generated in functions that set rsp in an unusual way, when it is not where it was at the entry.
[[noreturn]] void x64_nonlocal(X64Context& c, uint64_t target);
// Windows code: a C++ exception or an __except of the title arrived at the function that takes it, across host functions. Leaves the functions further in, runs the
// catch block, and returns the address where the function goes on, with the registers of its frame in `c`. `entry_rsp`: the stack pointer it was entered with.
uint64_t x64_land(X64Context& c, uint64_t entry_rsp);
// `pause`: a hint that the thread spins. Counts them and gives the processor away when they pile up.
void x64_pause(X64Context& c);

#include "x64_memory.h"
#include "x64_flags.h"
#include "x64_bits.h"
#include "x64_string.h"
#include "x64_atomic.h"
#include "x64_sse_scalar.h"
#include "x64_sse_packed.h"
#include "x64_avx.h"
#include "x64_x87.h"
#include "x64_mmx.h"
#include "x64_system.h"

#endif  // NUE_LEGACY_X64_CONTEXT_H
