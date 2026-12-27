// The memory of the machine that the floating point tests run their guests on, and the runtime header of those guests: 256 KiB of main memory where the Dreamcast has it, the store queues, and a device everywhere else.
#pragma once

#include "nue_legacy/sh/memory.hpp"

namespace nue::legacy::sh::test {

inline constexpr uint32_t kFpuRam = 0x8C000000u, kFpuRamBytes = 0x40000, kFpuProgram = 0x8C010000u, kFpuData = 0x8C001000u, kFpuStack = 0x8C00F000u, kFpuDevice = 0xA05F8000u;

struct FpuMemory {
    static constexpr bool big_endian = false;
    static constexpr uint32_t code_mask = 0x1FFFFFFFu;
    static constexpr bool direct(uint32_t a) { return a - kFpuRam < kFpuRamBytes; }
    static constexpr uint32_t offset(uint32_t a) { return a - kFpuRam; }
    static uint8_t* inner(Context& ctx, uint32_t a) { return a >> 26 == 0x38 ? reinterpret_cast<uint8_t*>(ctx.sq) + (a & 0x3F) : nullptr; }
};

}  // namespace nue::legacy::sh::test

#ifdef SH_PROFILE
#define SH_MEMORY ::nue::legacy::sh::test::FpuMemory
#define SH_CHECK_MODES                  // what the tool wrote for one mode stops the test when it runs in another
#endif
