// The Dreamcast as its recompiled code and the host functions that it calls see it: guest memory, calling conventions, the objects behind ctx.services.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"
#include "nue_legacy/sh/abi.hpp"

namespace nue::legacy::dreamcast {

using sh::Context;

// Guest memory. Main memory lies in the arena at 0x8C000000, the view that programs live in; the others (0x0C..., 0xAC..., the repetitions) go to the bridge, which folds them.
struct Memory {
    static constexpr bool big_endian = false;
    static constexpr uint32_t code_mask = 0x1FFFFFFFu;
    static constexpr bool direct(uint32_t a) { return a - kRam < kRamBytes; }
    static constexpr uint32_t offset(uint32_t a) { return a; }
    // The two store queues at 0xE0000000, and the 8 KiB of cache used as memory at 0x7C000000: two banks of 4 KiB by address bit 13. While the program chooses the bank by bit 25 (CCR.OIX), or has the cache as a
    // cache, ctx.scratch is null and the bridge answers.
    static uint8_t* inner(Context& ctx, uint32_t a) {
        if (a >> 26 == 0x38) return reinterpret_cast<uint8_t*>(ctx.sq) + (a & 0x3F);
        if (a >> 26 == 0x1F && ctx.scratch) return ctx.scratch + ((a >> 1 & 0x1000) | (a & 0xFFF));
        return nullptr;
    }
};
// Host functions for programs of the maker's compiler, and for KallistiOS.
struct Env { using Memory = dreamcast::Memory; static constexpr sh::Profile profile = sh::Profile::sh4; static constexpr sh::Convention convention = sh::Convention::hitachi; };
struct GccEnv : Env { static constexpr sh::Convention convention = sh::Convention::gcc; };

// Objects that host functions find through ctx.services (sh::service<T>(ctx, kBootRom)).
enum Service : unsigned { kMachine, kBootRom, kUserService = 8, kServiceCount = 16 };

}  // namespace nue::legacy::dreamcast
