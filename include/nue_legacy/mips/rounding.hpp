// The rounding mode of the processor's floating point, which guest and host share and want differently.
//
// A program of the Nintendo 64 or the PSP chooses how its results are rounded: fcr31 bits 0-1, 0 to the nearest, 1 towards zero, 2 up, 3 down. Recompiled code is plain floating point of the host, so it runs
// with the host's control register set to that; everything of the host (libraries, devices, the mixer) runs with the usual mode. Whoever crosses the border says so:
//
//   guest_function, call_guest (abi.hpp) and the words MIPS_CHECKPOINT, MIPS_SYSCALL, ... (recomp.h) do it already;
//   `ctc1` writes ctx.fcr31 and calls guest_rounding_changed(ctx);
//   a kernel or a bridge that calls Host::run itself puts enter_guest(ctx) before it and leave_guest(ctx) after it.
//
// Host::missing, cop0_read, cop0_write, device_read and device_write are called in the guest's mode: they work with whole numbers. Strands keep the control register of each, so a switch needs nothing.
// It costs one test while the program is in the usual mode. PlayStation has no floating point, and the PlayStation 2 only rounds towards zero, by its own functions (ops/ee_float.hpp): nothing is done for them.
//
// The other choice in fcr31, FS (bit 24: a result too small for a normal number becomes zero), never reaches the host. No host does what the consoles do: ARM takes small operands for zero as well, and decides
// before it rounds; x86 also clears a small number that is added to zero, which the PSP keeps; and the Nintendo 64 may answer with the smallest normal number instead of zero. The operations look at the bit
// themselves (ops/fpu.hpp), so results are the same on every host, and the mode that most games of the Nintendo 64 run in, FS and nearest, costs nothing at the border.
#pragma once

#include "nue_legacy/mips/context.hpp"

#include <type_traits>

#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace nue::legacy::mips {

// Bits of fcr31. kFcr31Modes: those that the host's control register follows.
inline constexpr uint32_t kFcr31Rounding = 3, kFcr31Flush = 1u << 24, kFcr31Condition = 1u << 23, kFcr31Modes = kFcr31Rounding;

template <class Context> inline constexpr bool chooses_rounding = std::is_same_v<Context, Vr4300Context> || std::is_same_v<Context, AllegrexContext>;

// Sets this host thread to the rounding mode in `fcr31`; 0 is the host's usual mode. Small numbers are kept in every case. The fences keep what the guest calculated before the change before it, and what it
// calculates next after it: all of it is read from the context and stored there.
inline void set_float_modes(uint32_t fcr31) {
#if defined(__clang__) || defined(__GNUC__)
    __asm__ __volatile__("" : : : "memory");
#endif
#if defined(__x86_64__) || defined(_M_X64)
    constexpr uint32_t rounding[4] = {0x0000, 0x6000, 0x4000, 0x2000};                       // MXCSR bits 13-14: 1 is down, 2 up, 3 towards zero. Bit 15 makes small results zero
    _mm_setcsr((_mm_getcsr() & ~0xE000u) | rounding[fcr31 & kFcr31Rounding]);
#elif defined(__aarch64__) || defined(_M_ARM64)
    constexpr uint64_t rounding[4] = {0ull << 22, 3ull << 22, 1ull << 22, 2ull << 22};       // FPCR bits 22-23: 1 is up, 2 down, 3 towards zero. Bit 24 makes small numbers zero
    uint64_t control;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(control));
    control = (control & ~(uint64_t(7) << 22)) | rounding[fcr31 & kFcr31Rounding];
    __asm__ __volatile__("msr fpcr, %0" : : "r"(control));
#else
#error "legacy_mips: no floating point control for this processor"
#endif
#if defined(__clang__) || defined(__GNUC__)
    __asm__ __volatile__("" : : : "memory");
#endif
}

template <class Context> inline void enter_guest([[maybe_unused]] const Context& ctx) {
    if constexpr (chooses_rounding<Context>) if (ctx.fcr31 & kFcr31Modes) [[unlikely]] set_float_modes(ctx.fcr31);
}
template <class Context> inline void leave_guest([[maybe_unused]] const Context& ctx) {
    if constexpr (chooses_rounding<Context>) if (ctx.fcr31 & kFcr31Modes) [[unlikely]] set_float_modes(0);
}
// In guest code, after ctx.fcr31 was written.
template <class Context> inline void guest_rounding_changed([[maybe_unused]] const Context& ctx) {
    if constexpr (chooses_rounding<Context>) set_float_modes(ctx.fcr31);
}

}  // namespace nue::legacy::mips
