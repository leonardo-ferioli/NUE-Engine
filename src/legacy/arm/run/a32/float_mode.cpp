// The host's floating-point control register while recompiled code of an ARM11 runs.
#include "nue_legacy/arm/a32/run.hpp"
#if defined(__x86_64__)
#include <immintrin.h>
#endif

namespace nue::legacy::arm {
namespace {
#if defined(__x86_64__)
constexpr uint64_t kModeBitsOfHost = 0xE040;                                        // flush to zero, rounding, denormals are zeros
uint64_t host_control() { return _mm_getcsr(); }
void set_host_control(uint64_t v) { _mm_setcsr(uint32_t(v)); }
uint64_t mode_of(uint32_t fpscr) {
    constexpr uint64_t kRounding[4] = {0x0000, 0x4000, 0x2000, 0x6000};             // nearest, up, down, towards zero: up and down have each other's number here
    return kRounding[fpscr >> 22 & 3] | (fpscr >> 24 & 1 ? 0x8040u : 0u);
}
#else
constexpr uint64_t kModeBitsOfHost = 0x03C00000;                                    // default NaN, flush to zero, rounding: the same bits in the same places
uint64_t host_control() { uint64_t v; __asm__ volatile("mrs %0, fpcr" : "=r"(v)); return v; }
void set_host_control(uint64_t v) { __asm__ volatile("msr fpcr, %0" : : "r"(v)); }
uint64_t mode_of(uint32_t fpscr) { return fpscr & kModeBitsOfHost; }
#endif
void apply(uint32_t fpscr) {
    const uint64_t now = host_control(), wanted = (now & ~kModeBitsOfHost) | mode_of(fpscr);
    if (now != wanted) set_host_control(wanted);
}
}  // namespace

void a32_set_fpscr(A32Context& c, uint32_t value) {
    c.fpscr = value;
    apply(value);
}
A32GuestMode::A32GuestMode(const A32Context& c) : control_(host_control()) { apply(c.fpscr); }
A32GuestMode::~A32GuestMode() { if (host_control() != control_) set_host_control(control_); }
A32HostMode::A32HostMode(const A32Context& c) : c_(c) { apply(0); }
A32HostMode::~A32HostMode() { apply(c_.fpscr); }

}  // namespace nue::legacy::arm
