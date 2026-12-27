// The random numbers of the vector unit. Its state is in the control registers RCX0 to RCX7: 16 bits of A, B, C and D in the lower halves of 0 to 3, the other 16 in 4 to 7, and E in bits 16 to 19 of all eight, four bits
// in each. A number is the sum of three generators: A steps with 69069 * A + 1, B is a xorshift by 13, 17 and 5, and D follows from the two before it with a carry in E.
//
// The three are known generators (Marsaglia); that the console has them, how its state lies in the registers and how a seed gets there is what PPSSPP's comments tell of tests on it (MIPSVFPUUtils.cpp, GPL-2.0-or-later,
// 29f0a23d; written again, not copied). They call the carry into E a guess that agrees with all the data they have.
#pragma once

#include "nue_legacy/mips/ops/vfpu_control.hpp"

namespace nue::legacy::mips::ops::vfpu {

inline uint32_t next_random(AllegrexContext& ctx) {
    uint32_t* const r = ctx.vfpu_control + kRandom;
    uint32_t part[4], e = 0;
    for (unsigned i = 0; i < 4; ++i) part[i] = (r[i] & 0xFFFF) | r[i + 4] << 16;
    for (unsigned i = 0; i < 8; ++i) e |= (r[i] >> 16 & 15) << 4 * i;
    auto& [a, b, c, d] = part;
    a = a * 69069u + 1u;
    b ^= b << 13;
    b ^= b >> 17;
    b ^= b << 5;
    const uint32_t next = 2 * d + c + e;
    e = uint32_t((uint64_t(c) + (d >> 1) + e) >> 32);
    c = d;
    d = next;
    for (unsigned i = 0; i < 4; ++i) {
        r[i] = kOne | (e >> 4 * i & 15) << 16 | (part[i] & 0xFFFF);
        r[i + 4] = kOne | (e >> 4 * (i + 4) & 15) << 16 | part[i] >> 16;
    }
    return a + b + d;
}

// Both halves of the seed go into four registers each, and one of its eight digits beside them.
inline void vrnds(AllegrexContext& ctx, Lanes s, Prefix p = {}) {
    s = source(s, 1, p.s);
    const uint32_t seed = bits(s[0]);
    for (unsigned i = 0; i < 8; ++i) ctx.vfpu_control[kRandom + i] = kOne | (seed >> 4 * i & 15) << 16 | (seed >> (i < 4 ? 0 : 16) & 0xFFFF);
}
// kind 1: whole numbers (vrndi), 2: singles from 1 to 2 (vrndf1), 3: from 2 to 4 (vrndf2). The last lane gets the first number, and the d prefix is for it alone.
inline Result vrnd(AllegrexContext& ctx, unsigned n, unsigned kind, Prefix p = {}) {
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = n; i-- > 0;) {
        const uint32_t w = next_random(ctx);
        d[i] = number(kind == 1 ? w : (kind == 2 ? kOne : 0x40000000u) | (w & 0x7FFFFF));
    }
    return finish(d, n, for_last_lane(p.d, n));
}

}  // namespace nue::legacy::mips::ops::vfpu
