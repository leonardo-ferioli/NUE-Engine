// The memory of the machine that the pipeline tests run their guests on, and the places in it that the makers of the guests and the tests agree on. It is also the runtime header of those guests: a console's own looks
// like this. 128 KiB of main memory where the console of the processor has it, the same memory a second time past the cache (32 bits of address further by 0x20000000), one small memory inside the processor, and devices
// everywhere else.
#pragma once

#include "nue_legacy/sh/memory.hpp"

namespace nue::legacy::sh::test {

inline constexpr uint32_t ram_of(Profile p) { return p == Profile::sh4 ? 0x8C000000u : 0x06000000u; }
inline constexpr uint32_t program_of(Profile p) { return p == Profile::sh4 ? 0x8C010000u : 0x06004000u; }          // where the first program of a disc begins
inline constexpr uint32_t kRamBytes = 0x20000, kUncached = 0x20000000;

// From the beginning of the memory.
inline constexpr uint32_t kCounter = 0x1000, kWhere = 0x1004, kSeen = 0x1008, kFlag = 0x100C, kWord = 0x1010, kVectors = 0x1400, kNumbers = 0x1800, kTaskOne = 0x2100, kTaskTwo = 0x2200, kBuffer = 0x2300;
inline constexpr uint32_t kSecondStack = 0x2F00, kStack = 0x3F00, kStub = 0x17100, kLoaded = 0x18000, kData = 0x1E000;

template <Profile P> struct PipelineMemory {
    static constexpr bool big_endian = nue::legacy::sh::big_endian(P);
    static constexpr uint32_t code_mask = P == Profile::sh4 ? 0x1FFFFFFFu : 0x07FFFFFFu;
    static constexpr bool direct(uint32_t a) { return a - ram_of(P) < kRamBytes; }
    static constexpr uint32_t offset(uint32_t a) { return a - ram_of(P); }
    static uint8_t* inner(Context& ctx, uint32_t a) {
        if constexpr (P == Profile::sh4) return a >> 26 == 0x38 ? reinterpret_cast<uint8_t*>(ctx.sq) + (a & 0x3F) : nullptr;
        else return (a & 0xFFFFF000u) == 0xC0000000u && ctx.scratch ? ctx.scratch + (a & 0xFFF) : nullptr;
    }
};

}  // namespace nue::legacy::sh::test

#if defined(SH_PROFILE) && !defined(SH_MEMORY)
#define SH_MEMORY ::nue::legacy::sh::test::PipelineMemory<SH_PROFILE>
#endif
