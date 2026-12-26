// The processor of the two consoles as a program sees it, and the floating-point mode of the host while guest code runs (nue_legacy/x64/runtime.hpp).
#include "nue_legacy/x64/runtime.hpp"

#include "nue/core.h"

#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace nue::legacy::x64 {

// From AMD's public manual (BKDG for family 16h) for the feature bits, the same answers as src/legacy/xone/system/system.cpp gives. Programs choose code paths with
// them, so nothing is claimed that the recompiler does not translate.
void cpuid_jaguar(X64Context& c) {
    const uint32_t leaf = uint32_t(c.r[RAX]), sub = uint32_t(c.r[RCX]);
    uint32_t a = 0, b = 0, cc = 0, d = 0;
    switch (leaf) {
    case 0: a = 0xD; std::memcpy(&b, "Auth", 4); std::memcpy(&d, "enti", 4); std::memcpy(&cc, "cAMD", 4); break;
    case 1:
        a = 0x00700F00;                                     // family 16h, model 0
        b = 8u << 16 | 8u << 8;                             // eight logical processors, 64-byte cache lines
        cc = 1u << 0 | 1u << 1 | 1u << 3 | 1u << 9 | 1u << 13 | 1u << 19 | 1u << 20 | 1u << 22 | 1u << 23 | 1u << 25 | 1u << 26 | 1u << 27 | 1u << 28 | 1u << 29;
        // SSE3, PCLMUL, MONITOR, SSSE3, CMPXCHG16B, SSE4.1, SSE4.2, MOVBE, POPCNT, AES, XSAVE, OSXSAVE, AVX, F16C
        d = 0x178BFBFF;
        break;
    case 7: if (sub == 0) b = 1u << 3; break;               // BMI1
    case 0xD: if (sub == 0) { a = 7; b = cc = 832; } else if (sub == 2) { a = 256; b = 576; } break;
    case 0x80000000: a = 0x80000008; break;
    case 0x80000001: cc = 1u << 0 | 1u << 5 | 1u << 6 | 1u << 8; d = 1u << 27 | 1u << 29 | 1u << 20 | 0x0183F3FF; break;       // LAHF, ABM, SSE4A, PREFETCHW; RDTSCP, 64-bit, NX
    case 0x80000002: std::memcpy(&a, "AMD ", 4); std::memcpy(&b, "Jagu", 4); std::memcpy(&cc, "ar  ", 4); break;
    case 0x80000006: cc = 2048u << 16 | 8u << 12 | 1u << 8 | 64; break;
    case 0x80000008: a = 48u << 8 | 40; cc = 7; break;
    default: break;
    }
    c.r[RAX] = a; c.r[RBX] = b; c.r[RCX] = cc; c.r[RDX] = d;
}

namespace {
#if defined(__x86_64__) || defined(_M_X64)
uint64_t host_mode() { return _mm_getcsr(); }
void set_host_mode(uint64_t mode) { _mm_setcsr(static_cast<unsigned>(mode)); }
uint64_t mode_of(uint32_t mxcsr) { return (mxcsr & 0xE040u) | 0x1F80u; }              // rounding, FTZ and DAZ; every exception stays masked and no flag is set
#elif defined(__aarch64__)
uint64_t host_mode() { uint64_t v; __asm__ volatile("mrs %0, fpcr" : "=r"(v)); return v; }
void set_host_mode(uint64_t mode) { __asm__ volatile("msr fpcr, %0" : : "r"(mode)); }
uint64_t mode_of(uint32_t mxcsr) {                                                     // ARM has one bit for flushing results and operands: either of x86's sets it
    static constexpr uint64_t kRounding[4] = {0, 2, 1, 3};                            // nearest, down, up, zero there; nearest, up, down, zero here
    return kRounding[mxcsr >> 13 & 3] << 22 | uint64_t((mxcsr & 0x8040u) != 0) << 24;
}
#else
uint64_t host_mode() { return 0; }
void set_host_mode(uint64_t) {}
uint64_t mode_of(uint32_t) { return 0; }
#endif
}  // namespace

void apply_mxcsr(uint32_t mxcsr) { set_host_mode(mode_of(mxcsr)); }
HostFloatMode::HostFloatMode() : saved_(host_mode()) {}
HostFloatMode::~HostFloatMode() { set_host_mode(saved_); }

}  // namespace nue::legacy::x64

// Code that waits spins with `pause`: on the console it had whole cores. 64 in a row without anything else of the run time in between, and the thread sleeps a little.
void x64_pause(X64Context& c) {
    if (++c.pause_streak < 64) {
#if defined(__x86_64__) || defined(_M_X64)
        _mm_pause();
#elif defined(__aarch64__)
        __asm__ volatile("yield");
#endif
        return;
    }
    c.pause_streak = 0;
    nue_sleep_ns(20'000, NUE_SLEEP_COARSE);
}
