// The arithmetic that the BIOSes of Game Boy Advance and Nintendo DS do for a program.
#pragma once
#include <cstdint>

namespace nue::legacy::handheld {

struct Division { int32_t quotient = 0, remainder = 0; uint32_t magnitude = 0; };           // r0, r1, r3
// By zero: +1 or -1 by the sign of `n`, the remainder n, the magnitude 1. The console gives that for -1, 0 and 1 and does not come back for the others.
constexpr Division divide(int32_t n, int32_t d) {
    if (d == 0) return {n < 0 ? -1 : 1, n, 1};
    const int64_t q = int64_t(n) / d;                                                       // 64 bits: INT32_MIN / -1
    return {int32_t(uint32_t(q)), int32_t(int64_t(n) - q * d), uint32_t(q < 0 ? -q : q)};
}
constexpr uint32_t square_root(uint32_t v) {                                                // rounded down
    uint32_t root = 0;
    for (uint32_t bit = 1u << 15; bit; bit >>= 1) {
        const uint32_t next = root | bit;
        if (next * next <= v) root = next;
    }
    return root;
}

}  // namespace nue::legacy::handheld
