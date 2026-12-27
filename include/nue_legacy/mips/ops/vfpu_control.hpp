// The control registers of the vector unit: 0 to 2 the prefixes, 3 the conditions of vcmp, 4 INF4, 7 REV, 8 to 15 the state of the random numbers. mfvc and mtvc call them 128 to 143.
#pragma once

#include "nue_legacy/mips/ops/vfpu_prefix.hpp"

namespace nue::legacy::mips::ops::vfpu {

inline constexpr unsigned kConditions = 3, kRandom = 8, kControls = 16;

// What a thread finds in them when it starts, for who makes contexts (PPSSPP, MIPS.cpp).
inline void reset_control(AllegrexContext& ctx) {
    constexpr uint32_t start[kControls] = {kInOrder, kInOrder, 0, 0x3F, 0, 0, 0, 0x7772CEAB, 0x3F800001, 0x3F800002, 0x3F800004, 0x3F800008, kOne, kOne, kOne, kOne};
    std::memcpy(ctx.vfpu_control, start, sizeof start);
}

// A register that does not exist reads as 0 here (vmfvc); mfvc leaves its general register alone.
inline uint32_t read_control(const AllegrexContext& ctx, unsigned reg) { return reg < kControls ? ctx.vfpu_control[reg] : 0; }
// 5, 6 and 7 cannot be written. The registers of the random numbers keep the 1.0 that is in their upper bits.
inline void write_control(AllegrexContext& ctx, unsigned reg, uint32_t value) {
    switch (reg) {
    case 0: case 1: ctx.vfpu_control[reg] = value & 0xFFFFF; break;
    case 2: ctx.vfpu_control[2] = value & 0xFFF; break;
    case 3: ctx.vfpu_control[3] = value & 0x3F; break;
    case 4: ctx.vfpu_control[4] = value; break;
    case 5: case 6: case 7: break;
    default: if (reg < kControls) ctx.vfpu_control[reg] = (value & 0xFFFFF) | kOne; break;
    }
}

}  // namespace nue::legacy::mips::ops::vfpu
