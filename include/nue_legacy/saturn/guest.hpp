// The Saturn as its recompiled code and the host functions that it calls see it: guest memory, calling convention, the objects behind ctx.services.
#pragma once

#include "nue_legacy/saturn/saturn.hpp"
#include "nue_legacy/sh/abi.hpp"

namespace nue::legacy::saturn {

using sh::Context;

// Guest memory. Both work memories lie in the arena where programs see them, and are read directly in the cached and in the uncached view; everything else goes to the bridge.
struct Memory {
    static constexpr bool big_endian = true;
    static constexpr uint32_t code_mask = 0x07FFFFFFu;
    static constexpr bool direct(uint32_t a) { const uint32_t part = a & 0xDFF00000u; return part == kHighRam || part == kLowRam; }
    static constexpr uint32_t offset(uint32_t a) { return a & 0x07FFFFFFu; }
    // The 4 KiB of cache of each processor, which some programs use as memory.
    static uint8_t* inner(Context& ctx, uint32_t a) { return (a & 0xFFFFF000u) == 0xC0000000u && ctx.scratch ? ctx.scratch + (a & 0xFFF) : nullptr; }
};
struct Env { using Memory = saturn::Memory; static constexpr sh::Profile profile = sh::Profile::sh2; static constexpr sh::Convention convention = sh::Convention::hitachi; };

// Objects that host functions find through ctx.services (sh::service<T>(ctx, kBios)).
enum Service : unsigned { kMachine, kBios, kUserService = 8, kServiceCount = 16 };

}  // namespace nue::legacy::saturn
