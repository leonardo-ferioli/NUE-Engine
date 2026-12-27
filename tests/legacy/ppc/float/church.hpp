// The estimates of the 750 family as Andrew Church's test of that processor computes them (ppc750cl.s, "No copyright is claimed on this file"; it ran without a failure
// on a Wii U): his numbers and his steps, on the bits of a single for fres and of a double for frsqrte. The tables of float.h come from elsewhere and are in another form.
#pragma once
#include "float/soft.hpp"

namespace nue::legacy::ppc::test {

struct Interval { uint16_t base, delta; };
inline constexpr Interval kChurchFres[32] = {
    {0x3FFC, 0x3E1}, {0x3C1C, 0x3A7}, {0x3875, 0x371}, {0x3504, 0x340}, {0x31C4, 0x313}, {0x2EB1, 0x2EA}, {0x2BC8, 0x2C4}, {0x2904, 0x2A0},
    {0x2664, 0x27F}, {0x23E5, 0x261}, {0x2184, 0x245}, {0x1F40, 0x22A}, {0x1D16, 0x212}, {0x1B04, 0x1FB}, {0x190A, 0x1E5}, {0x1725, 0x1D1},
    {0x1554, 0x1BE}, {0x1396, 0x1AC}, {0x11EB, 0x19B}, {0x104F, 0x18B}, {0x0EC4, 0x17C}, {0x0D48, 0x16E}, {0x0BD7, 0x15B}, {0x0A7C, 0x15B},
    {0x0922, 0x143}, {0x07DF, 0x143}, {0x069C, 0x12D}, {0x056F, 0x12D}, {0x0442, 0x11A}, {0x0328, 0x11A}, {0x020E, 0x108}, {0x0106, 0x106}};
inline constexpr Interval kChurchFrsqrte[32] = {                        // first the odd exponents
    {0x7FF4, 0x7A4}, {0x7852, 0x700}, {0x7154, 0x670}, {0x6AE4, 0x5F2}, {0x64F2, 0x584}, {0x5F6E, 0x524}, {0x5A4C, 0x4CC}, {0x5580, 0x47E},
    {0x5102, 0x43A}, {0x4CCA, 0x3FA}, {0x48D0, 0x3C2}, {0x450E, 0x38E}, {0x4182, 0x35E}, {0x3E24, 0x332}, {0x3AF2, 0x30A}, {0x37E8, 0x2E6},
    {0x34FD, 0x568}, {0x2F97, 0x4F3}, {0x2AA5, 0x48D}, {0x2618, 0x435}, {0x21E4, 0x3E7}, {0x1DFE, 0x3A2}, {0x1A5C, 0x365}, {0x16F8, 0x32E},
    {0x13CA, 0x2FC}, {0x10CE, 0x2D0}, {0x0DFE, 0x2A8}, {0x0B57, 0x283}, {0x08D4, 0x261}, {0x0673, 0x243}, {0x0431, 0x226}, {0x020B, 0x20B}};

inline uint32_t church_fres(uint32_t x) {
    const uint32_t sign = x & 0x80000000u;
    int e = int(x >> 23 & 0xFF);
    uint32_t m = x & 0x7FFFFF;
    if (e == 255) return m ? x | 0x400000u : sign;
    if (e == 0) {
        if (m == 0) return sign | 0x7F800000u;
        if (m < 0x200000) return sign | 0x7F7FFFFFu;
        m <<= 1;
        if (!(m & 0x800000)) { m <<= 1; e = -1; }
        m &= 0x7FFFFF;
    }
    const Interval& t = kChurchFres[m >> 18];
    e = 253 - e;
    uint32_t v = ((uint32_t(t.base) << 10) - t.delta * (m >> 8 & 0x3FF)) >> 1;
    if (e <= 0) {
        v = (v | 0x800000) >> (e < 0 ? 2 : 1);
        e = 0;
    }
    return sign | uint32_t(e) << 23 | v;
}
inline uint64_t church_frsqrte(uint64_t x) {
    int64_t e = int64_t(x >> 52 & 0x7FF);
    uint64_t m = x & kFraction;
    if (e == 0x7FF && m) return x | 0x0008000000000000ull;
    if (e == 0 && m == 0) return x | kInfinity;
    if (x >> 63) return kDefaultNaN;
    if (e == 0x7FF) return 0;
    if (e == 0) {
        for (;; --e) if ((m <<= 1) & 1ull << 52) break;
        m &= kFraction;
    }
    const Interval& t = kChurchFrsqrte[(m >> 48) | (e & 1 ? 0 : 16)];
    const uint64_t v = (uint64_t(t.base) << 11) - t.delta * (m >> 37 & 0x7FF);
    return uint64_t(3068 - e) >> 1 << 52 | v << 26;
}

}  // namespace nue::legacy::ppc::test
