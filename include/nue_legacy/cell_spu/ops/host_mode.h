// The state of the host's floating point in which an SPU runs: cut off instead of rounded, denormal numbers read and written as 0. The fast forms of float.h and convert.h
// are only right in it. Part of ops.h; FloatMode (runtime.hpp) is the guard that a thread holds.
//
//   const uint32_t before = spu_host_mode_enter();   ...   spu_host_mode_leave(before);
//
// To the compiler, arithmetic has nothing to do with this state: it may move an operation across the change. So the code that computes belongs into a function that is called in
// between and not inlined, as recompiled code and the interpreter are.
#pragma once
#include <cmath>
#include <cstdint>

#include <x86/sse4.1.h>

namespace nue::legacy::cell_spu {

#if defined(__x86_64__) || defined(_M_X64)
inline constexpr uint32_t kSpuHostMode = 0xE040;                        // MXCSR: round toward zero, results and operands that are denormal are 0
inline uint32_t spu_host_mode() { return simde_mm_getcsr(); }
inline void spu_host_mode_set(uint32_t mode) { simde_mm_setcsr(mode); }
#elif defined(__aarch64__) || defined(_M_ARM64)
inline constexpr uint32_t kSpuHostMode = 0x01C00000;                    // FPCR: round toward zero, FZ
inline uint32_t spu_host_mode() { uint64_t v; __asm__ __volatile__("mrs %0, fpcr" : "=r"(v)); return uint32_t(v); }
inline void spu_host_mode_set(uint32_t mode) { __asm__ __volatile__("msr fpcr, %0" : : "r"(uint64_t(mode))); }
#else
#error "nue_legacy/cell_spu: no floating-point control register for this processor"
#endif

inline bool spu_host_mode_is_set() { return (spu_host_mode() & kSpuHostMode) == kSpuHostMode; }
inline uint32_t spu_host_mode_enter() {                                 // gives the state to leave it with
    const uint32_t before = spu_host_mode();
    spu_host_mode_set(before | kSpuHostMode);
    return before;
}
inline void spu_host_mode_leave(uint32_t before) { spu_host_mode_set(before); }

}  // namespace nue::legacy::cell_spu
