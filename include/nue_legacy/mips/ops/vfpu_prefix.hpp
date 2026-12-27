// The three prefixes of the vector unit: vpfxs, vpfxt and vpfxd change how the next vector instruction reads its two operands and writes its result, and are used up by it.
//
//   s, t   for lane i: bits 2i and 2i+1 which lane is read; bit 8+i without its sign; bit 12+i a constant instead, chosen by the first two and the sign bit (0, 1, 2, 1/2, or 3, 1/3, 1/4, 1/6); bit 16+i negated
//   d      for lane i: bits 2i and 2i+1 are 1 to clamp the result to 0 .. 1, 3 to clamp it to -1 .. 1; bit 8+i: the lane is not written
//
// Every instruction takes a Prefix; without one it reads and writes as it stands. Many use the prefixes for themselves (vneg is a vmov that negates, vocp takes its 1 from the constants of t), so a prefix before
// them changes them in ways that look odd: each instruction says what it does with them. All of that is read from the comments of PPSSPP, which tested it on a console (Core/MIPS/InterpreterVFPU.cpp, GPL-2.0-or-later,
// 29f0a23d; nothing is copied).
#pragma once

#include "nue_legacy/mips/ops/vfpu_lanes.hpp"

namespace nue::legacy::mips::ops::vfpu {

inline constexpr uint32_t kInOrder = 0xE4;                                             // lanes x, y, z, w: no s or t prefix
struct Prefix { uint32_t s = kInOrder, t = kInOrder, d = 0; };

// ---- the words of vpfxs and vpfxt, for the instructions that use them themselves
constexpr uint32_t lanes_word(unsigned x, unsigned y, unsigned z, unsigned w) { return x | y << 2 | z << 4 | w << 6; }
constexpr uint32_t flags(unsigned x, unsigned y, unsigned z, unsigned w) { return x | y << 1 | z << 2 | w << 3; }
constexpr uint32_t absolute_word(unsigned lanes) { return lanes << 8; }                // `lanes`: bits 0 to 3
constexpr uint32_t negative_word(unsigned lanes) { return lanes << 16; }
inline constexpr uint32_t kAnyLane = 0xFF;                                             // the bits that choose lanes
enum class Constant : uint32_t { zero, one, two, half, three, third, fourth, sixth };
constexpr uint32_t constant_word(unsigned lane, Constant c) { return (uint32_t(c) & 3) << 2 * lane | (uint32_t(c) >> 2) << (8 + lane) | 1u << (12 + lane); }
constexpr uint32_t constants_word(Constant x, Constant y, Constant z, Constant w) { return constant_word(0, x) | constant_word(1, y) | constant_word(2, z) | constant_word(3, w); }
constexpr uint32_t constants_word(Constant c) { return constants_word(c, c, c, c); }
constexpr uint32_t rewritten(uint32_t prefix, uint32_t without, uint32_t with) { return (prefix & ~without) | with; }

inline constexpr uint32_t kConstants[8] = {0, kOne, 0x40000000, 0x3F000000, 0x40400000, 0x3EAAAAAB, 0x3E800000, 0x3E2AAAAB};

// An operand of n lanes, read through a prefix. A lane that the operand does not have reads as 0; most instructions make the result 0 as well (without()).
inline Lanes source(Lanes v, unsigned n, uint32_t prefix) {
    if (prefix == kInOrder) return v;
    Lanes out = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) {
        const unsigned lane = prefix >> 2 * i & 3;
        const bool absolute = (prefix >> (8 + i) & 1) != 0;
        uint32_t b;
        if (prefix >> (12 + i) & 1) {
            b = kConstants[lane + (absolute ? 4 : 0)];
        } else {
            b = lane < n ? bits(v[lane]) : 0;
            if (absolute) b &= kMagnitude;
        }
        if (prefix >> (16 + i) & 1) b ^= kSign;
        out[i] = number(b);
    }
    return out;
}

// The lanes, as bits, for which a prefix asks for one that an operand of n lanes does not have.
constexpr uint32_t beyond(unsigned n, uint32_t prefix) {
    uint32_t lanes = 0;
    for (unsigned i = 0; i < n; ++i) if ((prefix >> 2 * i & 3) >= n && !(prefix >> (12 + i) & 1)) lanes |= 1u << i;
    return lanes;
}
// Those lanes of the result are 0.
inline Lanes without(Lanes d, uint32_t lanes) {
    if (lanes) for (unsigned i = 0; i < 4; ++i) if (lanes >> i & 1) d[i] = 0;
    return d;
}

// A NaN stays, and -0 clamped to 0 .. 1 is +0.
inline float clamp(float v, float low, float high) { return v >= high ? high : v <= low ? low : v; }

// What the d prefix does to a result of n lanes: the clamps, and which lanes are kept.
inline Lanes saturated(Lanes d, unsigned n, uint32_t prefix) {
    for (unsigned i = 0; i < n; ++i) {
        const uint32_t how = prefix >> 2 * i & 3;
        if (how == 1) d[i] = clamp(d[i], 0.0f, 1.0f);
        else if (how == 3) d[i] = clamp(d[i], -1.0f, 1.0f);
    }
    return d;
}
constexpr uint32_t kept(uint32_t prefix) { return prefix >> 8 & 15; }
inline Result finish(Lanes d, unsigned n, uint32_t prefix) {
    if (prefix & 0xFF) d = saturated(d, n, prefix);
    return {d, kept(prefix)};
}
inline Result masked(Lanes d, uint32_t prefix) { return {d, kept(prefix)}; }           // for the instructions that do not clamp

// Instructions that work out one lane after the other (vdiv, vrcp, vsin and their like) and the last row of a matrix see the prefix only at their last lane, and take there what it says for the first one.
constexpr uint32_t for_last_lane(uint32_t d, unsigned n) { return (d & 0x100) << (n - 1) | (d & 3) << 2 * (n - 1); }
inline Lanes last_source(Lanes v, unsigned n, uint32_t prefix) {
    if (prefix == kInOrder) return v;
    const Lanes one = source(Lanes{v[n - 1], 0, 0, 0}, 1, prefix);
    v[n - 1] = one[0];
    return v;
}

// ---- the prefixes that are waiting in the control registers
inline void forget_prefix(AllegrexContext& ctx) {
    ctx.vfpu_control[0] = ctx.vfpu_control[1] = kInOrder;
    ctx.vfpu_control[2] = 0;
}
// Uses them up. `known`: bit 0 for s, 1 for t, 2 for d: the recompiler has seen the instruction that sets this one, and gives its value instead of what the register holds.
inline Prefix take_prefix(AllegrexContext& ctx, unsigned known = 0, uint32_t s = kInOrder, uint32_t t = kInOrder, uint32_t d = 0) {
    const Prefix p = {known & 1 ? s : ctx.vfpu_control[0], known & 2 ? t : ctx.vfpu_control[1], known & 4 ? d : ctx.vfpu_control[2]};
    forget_prefix(ctx);
    return p;
}

}  // namespace nue::legacy::mips::ops::vfpu
