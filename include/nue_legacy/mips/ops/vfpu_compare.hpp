// Comparisons of the vector unit, the conditions that they leave for bvf, bvt and vcmovf, vcmovt, and the instructions that turn an order into numbers.
#pragma once

#include "nue_legacy/mips/ops/vfpu_arithmetic.hpp"
#include "nue_legacy/mips/ops/vfpu_control.hpp"

namespace nue::legacy::mips::ops::vfpu {

// The sixteen conditions of vcmp: false, equal, less, less or equal and their opposites; from 8 on questions about s alone: zero, NaN, infinite, either of the two, and their opposites.
inline bool holds(unsigned condition, float s, float t) {
    const uint32_t m = bits(s) & kMagnitude;
    const bool opposite = (condition & 4) != 0;
    bool yes = false;
    switch (condition & 11) {
    case 1: yes = s == t; break;
    case 2: yes = opposite ? !(s >= t) : s < t; break;                                  // ge and gt are not the opposites of lt and le: a NaN is neither
    case 3: yes = opposite ? !(s > t) : s <= t; break;
    case 8: yes = s == 0; break;
    case 9: yes = m > kInfinity; break;
    case 10: yes = m == kInfinity; break;
    case 11: yes = m >= kInfinity; break;
    default: break;
    }
    return yes != opposite;
}

// Bits 0 to 3 of the condition register: one for each lane that was compared, the others stay. 4: at least one of them, 5: all of them.
inline void vcmp(AllegrexContext& ctx, unsigned n, unsigned condition, Lanes s, Lanes t, Prefix p = {}) {
    s = source(s, n, p.s);
    t = source(t, n, p.t);
    uint32_t lanes = 0;
    for (unsigned i = 0; i < n; ++i) lanes |= uint32_t(holds(condition, s[i], t[i])) << i;
    const uint32_t mine = (1u << n) - 1;
    ctx.vfpu_control[kConditions] = (ctx.vfpu_control[kConditions] & ~(mine | 0x30u)) | lanes | (lanes ? 0x10u : 0u) | (lanes == mine ? 0x20u : 0u);
}

// Moves the lanes of s whose condition is `when`: 0 to 5 ask one condition for all of them, 6 each lane's own; there is no condition 7, it is always false. The other lanes get what is in d, read through the t prefix.
inline Result vcmov(const AllegrexContext& ctx, unsigned n, bool when, unsigned condition, Lanes d, Lanes s, Prefix p = {}) {
    s = source(s, n, p.s);
    d = source(d, n, p.t);
    const uint32_t conditions = ctx.vfpu_control[kConditions] & 0x3F;
    for (unsigned i = 0; i < n; ++i) if (((conditions >> (condition == 6 ? i : condition) & 1) != 0) == when) d[i] = s[i];
    return finish(d, n, p.d);
}

// -1, 0 or 1 as s is less, equal or greater. A NaN is a number beyond infinity on the side of its sign.
inline Result vscmp(unsigned n, Lanes s, Lanes t, Prefix p = {}) {
    s = source(s, n, p.s);
    t = source(t, n, p.t);
    const auto rank = [](float v) { const int32_t m = int32_t(bits(v) & kMagnitude); return bits(v) >> 31 ? -m : m; };
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) d[i] = float(int(rank(s[i]) > rank(t[i])) - int(rank(s[i]) < rank(t[i])));
    return finish(without(d, beyond(n, p.s) | beyond(n, p.t)), n, p.d);
}
// 1 where it is true, 0 where it is not or one of the two is a NaN.
inline Result vsge(unsigned n, Lanes s, Lanes t, Prefix p = {}) {
    s = source(s, n, p.s);
    t = source(t, n, p.t);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) d[i] = s[i] >= t[i] ? 1.0f : 0.0f;
    return masked(without(d, beyond(n, p.s) | beyond(n, p.t)), p.d);
}
inline Result vslt(unsigned n, Lanes s, Lanes t, Prefix p = {}) {
    s = source(s, n, p.s);
    t = source(t, n, p.t);
    Lanes d = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) d[i] = s[i] < t[i] ? 1.0f : 0.0f;
    return masked(without(d, beyond(n, p.s) | beyond(n, p.t)), p.d);
}
// The sign of x - 0: the 0 is a constant of the t prefix, which can make it 3 or -3. Numbers below the smallest normal one are 0, and a NaN has the sign of its bits.
inline Result vsgn(unsigned n, Lanes s, Prefix p = {}) {
    s = source(s, n, p.s);
    const Lanes zero = source(same(0), n, rewritten(p.t, kAnyLane, constants_word(Constant::zero)));
    const Lanes d = difference(s, zero);
    Lanes out = {0, 0, 0, 0};
    for (unsigned i = 0; i < n; ++i) out[i] = (bits(d[i]) & kInfinity) == 0 ? 0.0f : bits(d[i]) >> 31 ? -1.0f : 1.0f;
    return finish(without(out, beyond(n, p.s)), n, p.d);
}

}  // namespace nue::legacy::mips::ops::vfpu
