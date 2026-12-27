// The host's usual floating point inside the guest's. A Dreamcast program runs with results rounded towards zero, and recompiled code sets the host's control register to that; a device register that it
// writes is answered in that mode. Whoever computes with floating point there (a renderer that a register starts, a mixer) puts one of these first:
//
//   void Core::start_render() { machine::HostFloatScope usual; ... }
//
// It costs nothing worth measuring when the mode is the usual one already.
#pragma once

#include <cstdint>

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <xmmintrin.h>
#define NUE_MACHINE_MXCSR 1
#endif

namespace nue::legacy::machine {

class HostFloatScope {
public:
    HostFloatScope() : saved_(read()) { if ((saved_ & kModes) != 0) write(saved_ & ~kModes); }
    ~HostFloatScope() { if ((saved_ & kModes) != 0) write(saved_); }
    HostFloatScope(const HostFloatScope&) = delete;
    HostFloatScope& operator=(const HostFloatScope&) = delete;

#if defined(NUE_MACHINE_MXCSR)
    static constexpr uint64_t kModes = 0xE040;                     // rounding, results and operands too small for a normal number become zero
    static uint64_t read() { return _mm_getcsr(); }
    static void write(uint64_t v) { _mm_setcsr(uint32_t(v)); }
#elif defined(__aarch64__) || defined(_M_ARM64)
    static constexpr uint64_t kModes = uint64_t(7) << 22;
    static uint64_t read() { uint64_t v; __asm__ __volatile__("mrs %0, fpcr" : "=r"(v)); return v; }
    static void write(uint64_t v) { __asm__ __volatile__("msr fpcr, %0" : : "r"(v)); }
#else
    static constexpr uint64_t kModes = 0;                          // a 32-bit ARM host: no console with a floating point mode runs there
    static uint64_t read() { return 0; }
    static void write(uint64_t) {}
#endif
private:
    uint64_t saved_;
};

}  // namespace nue::legacy::machine
