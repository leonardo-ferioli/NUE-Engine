// Registers of the PowerPC family as the recompiled code and the bridges see them: Cell (PlayStation 3) and the 750 family (GameCube, Wii, Wii U).
// Names and shapes are those of src/legacy/x360 (XenonRecomp, MIT: docs/THIRD_PARTY_PPC.md), in a namespace, so that its printers carry over.
// Guest integers are big-endian in memory and native in registers.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <x86/sse4.1.h>

namespace nue::legacy::ppc {

// A general register, or a floating-point register of the Cell. The 750 family uses the low word only; what is above it has no meaning there.
union PPCRegister {
    int8_t s8;
    uint8_t u8;
    int16_t s16;
    uint16_t u16;
    int32_t s32;
    uint32_t u32;
    int64_t s64;
    uint64_t u64;
    float f32;
    double f64;
};

// A floating-point register of the 750 family: two halves. The first is what scalar code calls the register; both are kept as doubles, as the processor's own
// load and store of a context do. Single-precision results go to both halves, double-precision ones to the first.
struct alignas(16) PPCFRegister {
    union { double f64; uint64_t u64; int64_t s64; uint32_t u32; int32_t s32; };
    union { double ps1; uint64_t ps1_u64; };
};

// A vector register. Its bytes are in reverse order: guest byte 0 is u8[15], guest word 0 is u32[3]. Lanes are native; loads and stores reverse.
union alignas(16) PPCVRegister {
    int8_t s8[16];
    uint8_t u8[16];
    int16_t s16[8];
    uint16_t u16[8];
    int32_t s32[4];
    uint32_t u32[4];
    int64_t s64[2];
    uint64_t u64[2];
    float f32[4];
    double f64[2];
};

struct PPCXERRegister {
    uint8_t so, ov, ca;
    uint8_t count;                      // bytes to move, for lswx and stswx
    uint32_t get() const { return uint32_t(so) << 31 | uint32_t(ov) << 30 | uint32_t(ca) << 29 | (count & 0x7Fu); }
    void set(uint32_t v) { so = v >> 31; ov = v >> 30 & 1; ca = v >> 29 & 1; count = v & 0x7F; }
};

struct PPCCRRegister {
    uint8_t lt, gt, eq;
    union { uint8_t so, un; };

    template <class T> void compare(T left, T right, const PPCXERRegister& xer) noexcept {
        lt = left < right;
        gt = left > right;
        eq = left == right;
        so = xer.so;
    }
    void compare(double left, double right) noexcept {
        un = __builtin_isnan(left) || __builtin_isnan(right);
        lt = !un && left < right;
        gt = !un && left > right;
        eq = !un && left == right;
    }
    void setFromMask(simde__m128 mask, int all) noexcept { const int m = simde_mm_movemask_ps(mask); lt = m == all; gt = 0; eq = m == 0; so = 0; }
    void setFromMask(simde__m128i mask, int all) noexcept { const int m = simde_mm_movemask_epi8(mask); lt = m == all; gt = 0; eq = m == 0; so = 0; }
    uint32_t get() const { return uint32_t(lt) << 3 | uint32_t(gt) << 2 | uint32_t(eq) << 1 | so; }        // the four bits as mfcr shows them
    void set(uint32_t v) { lt = v >> 3 & 1; gt = v >> 2 & 1; eq = v >> 1 & 1; so = v & 1; }
};

// The rounding mode of FPSCR and the denormal mode, mapped onto the host's control register. `csr` is the host's value.
struct PPCFPSCRRegister {
    uint32_t csr;
    uint32_t bits;                      // what the guest wrote to the other fields: read back, never acted on
    static constexpr uint32_t kNearest = 0, kZero = 1, kUp = 2, kDown = 3;

#if defined(__x86_64__) || defined(_M_X64)
    static constexpr uint32_t kRoundShift = 13, kRoundMask = 0x6000, kFlushMask = 0x8040;
    static constexpr uint32_t kGuestToHost[4] = {0x0000, 0x6000, 0x4000, 0x2000};
    static constexpr uint32_t kHostToGuest[4] = {kNearest, kDown, kUp, kZero};
    static uint32_t getcsr() noexcept { return simde_mm_getcsr(); }
    static void setcsr(uint32_t v) noexcept { simde_mm_setcsr(v); }
#elif defined(__aarch64__) || defined(_M_ARM64)
    static constexpr uint32_t kRoundShift = 22, kRoundMask = 3u << 22, kFlushMask = 1u << 19 | 1u << 24;
    static constexpr uint32_t kGuestToHost[4] = {0u << 22, 3u << 22, 1u << 22, 2u << 22};
    static constexpr uint32_t kHostToGuest[4] = {kNearest, kUp, kDown, kZero};
    static uint32_t getcsr() noexcept { uint64_t v; __asm__ __volatile__("mrs %0, fpcr" : "=r"(v)); return uint32_t(v); }
    static void setcsr(uint32_t v) noexcept { __asm__ __volatile__("msr fpcr, %0" : : "r"(uint64_t(v))); }
#else
#error "nue_legacy/ppc: no floating-point control register for this processor"
#endif

    uint32_t loadFromHost() noexcept { csr = getcsr(); return kHostToGuest[(csr & kRoundMask) >> kRoundShift]; }
    void storeFromGuest(uint32_t value) noexcept { csr = (csr & ~kRoundMask) | kGuestToHost[value & 3]; setcsr(csr); }
    void enableFlushModeUnconditional() noexcept { csr |= kFlushMask; setcsr(csr); }
    void disableFlushModeUnconditional() noexcept { csr &= ~kFlushMask; setcsr(csr); }
    void enableFlushMode() noexcept { if ((csr & kFlushMask) != kFlushMask) [[unlikely]] enableFlushModeUnconditional(); }
    void disableFlushMode() noexcept { if (csr & kFlushMask) [[unlikely]] disableFlushModeUnconditional(); }
};
static_assert(PPCFPSCRRegister::kHostToGuest[PPCFPSCRRegister::kGuestToHost[2] >> PPCFPSCRRegister::kRoundShift] == 2 &&
              PPCFPSCRRegister::kHostToGuest[PPCFPSCRRegister::kGuestToHost[3] >> PPCFPSCRRegister::kRoundShift] == 3, "the two tables must undo each other");

}  // namespace nue::legacy::ppc
