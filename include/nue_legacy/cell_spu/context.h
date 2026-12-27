// An SPU as recompiled code, the interpreter and the console see it: 128 registers of 128 bits, 256 KiB of local store, channels.
//
// A register holds the 16 bytes of the guest in reverse order: guest byte 0 is u8[15], guest word 0 (the preferred slot) is u32[3], guest doubleword 0 is u64[1].
// Lanes are native, so an operation on elements of any width is the host's plain vector operation; loads and stores reverse the bytes (ops.h). The local store
// stays as the guest sees it, big-endian: a DMA transfer is a copy.
//
// Who drives: the program counter. A recompiled function returns whenever control leaves it, with `pc` = where to go on. It may call another recompiled function,
// and must look at `pc` when that returns: if it is not the address after the call, or `leave` is set, it returns as well. So a task switch, a stop or an odd
// return unwinds to run() (runtime.hpp), and nothing has to be classified as call or return beforehand.
#pragma once
#include <cmath>                       // simde asks for std::isnan and does not include it
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <x86/sse4.1.h>

namespace nue::legacy::cell_spu {

inline constexpr uint32_t kLocalStore = 0x40000, kAddressMask = kLocalStore - 1, kQuadMask = 0x3FFF0, kCodeMask = 0x3FFFC;

union alignas(16) SPURegister {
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
    simde__m128i v;
    simde__m128 vf;
    simde__m128d vd;
};

struct SPUImage;            // runtime.hpp
class SPUHost;              // host.hpp

struct alignas(64) SPUContext {
    SPURegister r[128];
    SPURegister fpscr;              // what fscrwr wrote, masked: W0 & 0xF07, W1 and W2 & 0x3F07, W3 & 0xF07
    uint32_t pc;                    // where to go on, whenever generated code or the interpreter has returned
    uint32_t srr0;
    uint32_t base;                  // the load address of the running image; 0 for one that has fixed addresses
    uint32_t leave;                 // SPULeave: why run() must stop, or look again at what is in the local store. 0: go on
    uint32_t interrupts;            // the enable bit
    uint32_t image_changed;         // counts writes to code (DMA, sync): run() compares the local store with its images again
    const SPUImage* image;          // the recompiled image that owns the code at pc; null: the interpreter runs
    SPUHost* host;                  // channels, stop, halt
    uint8_t* ls;                    // 256 KiB, aligned to 128. A raw SPU's lies in the guest's memory
    void* user;                     // of the host
};

enum SPULeave : uint32_t {
    kStay = 0,
    kStopped = 1,                   // stop or stopd: `pc` is after it, the code was given to the host
    kHalted = 2,                    // heq and the like
    kEnded = 3,                     // the host ends the thread
    kReload = 4,                    // code in the local store may have changed: run() goes on after it looked
};

using SPUFunc = void(SPUContext& ctx, uint8_t* ls);

inline uint32_t spu_word(const SPURegister& r, uint32_t i) { return r.u32[3 - i]; }                // guest word i
inline void spu_set_word(SPURegister& r, uint32_t i, uint32_t v) { r.u32[3 - i] = v; }
inline void spu_preferred(SPURegister& r, uint32_t v) { r.u32[0] = r.u32[1] = r.u32[2] = 0; r.u32[3] = v; }     // what rdch, brsl and gb leave

}  // namespace nue::legacy::cell_spu
