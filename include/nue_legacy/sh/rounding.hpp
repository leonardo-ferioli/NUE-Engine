// The floating point mode of the SH-4, which guest and host share and want differently. The Dreamcast starts with FPSCR = 0x00040001: results rounded towards zero, and numbers too small for a normal one are
// zero, as operand and as result. Recompiled code is plain floating point of the host, so it runs with the host's control register set to that; everything of the host runs with its usual mode. Whoever
// crosses the border says so:
//
//   guest_function, call_guest (abi.hpp) and the words SH_CHECKPOINT, SH_SLEEP, SH_TRAPA, SH_PREF (recomp.h) do it already;
//   `lds ...,fpscr` goes through write_fpscr (ops/status.hpp), which sets the new mode;
//   a bridge that calls Host::run itself puts enter_guest(ctx) before it and leave_guest(ctx) after it;
//   Host::read and write are called in the guest's mode: whoever computes with floating point there uses machine::HostFloatScope.
//
// A processor without floating point has fpscr 0, and nothing is done for it.
#pragma once

#include "nue_legacy/machine/float_scope.hpp"
#include "nue_legacy/sh/context.hpp"

namespace nue::legacy::sh {

inline constexpr uint32_t kFpscrModes = kFpscrRound | kFpscrDn;

// To the compiler the control register is nobody's operand: it may move a sum past the instruction that changes the mode. What the sum is made from and where it goes are memory (Context keeps bit patterns), and nothing
// that touches memory moves past this.
inline void keep_order() {
#if defined(__clang__) || defined(__GNUC__)
    __asm__ __volatile__("" : : : "memory");
#endif
}

// Sets this host thread to the modes in `fpscr`; 0 is the host's usual mode. RM 2 and 3 do not exist on the chip and count as 0.
inline void set_float_modes(uint32_t fpscr) {
    using Scope = machine::HostFloatScope;
    const bool zero = (fpscr & kFpscrRound) == 1, flush = (fpscr & kFpscrDn) != 0;
    keep_order();
#if defined(NUE_MACHINE_MXCSR)
    Scope::write((Scope::read() & ~Scope::kModes) | (zero ? 0x6000u : 0u) | (flush ? 0x8040u : 0u));                                        // MXCSR: RC, FZ and DAZ
#elif defined(__aarch64__) || defined(_M_ARM64)
    Scope::write((Scope::read() & ~Scope::kModes) | (zero ? uint64_t(3) << 22 : 0) | (flush ? uint64_t(1) << 24 : 0));                      // FPCR: RMode, FZ (operands and results)
#else
    (void)zero;
    (void)flush;
#endif
    keep_order();
}

inline void enter_guest(const Context& ctx) { if (ctx.fpscr & kFpscrModes) set_float_modes(ctx.fpscr); }
inline void leave_guest(const Context& ctx) { if (ctx.fpscr & kFpscrModes) set_float_modes(0); }

}  // namespace nue::legacy::sh
