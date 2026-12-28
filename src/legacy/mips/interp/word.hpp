// The fields of an instruction, and the way from a number in it to an argument of a template: the operations of ops/*.hpp take conditions and lanes as constants, because the recompiler knows them.
#pragma once

#include "nue_legacy/mips/profile.hpp"

#include <cstdint>
#include <type_traits>
#include <utility>

namespace nue::legacy::mips::interp {

struct Word {
    uint32_t bits = 0;

    constexpr unsigned op() const { return bits >> 26; }
    constexpr unsigned rs() const { return bits >> 21 & 31; }
    constexpr unsigned rt() const { return bits >> 16 & 31; }
    constexpr unsigned rd() const { return bits >> 11 & 31; }
    constexpr unsigned sa() const { return bits >> 6 & 31; }
    constexpr unsigned function() const { return bits & 63; }
    constexpr unsigned ft() const { return rt(); }
    constexpr unsigned fs() const { return rd(); }
    constexpr unsigned fd() const { return sa(); }
    constexpr uint32_t imm() const { return bits & 0xFFFF; }
    constexpr int32_t simm() const { return int16_t(uint16_t(bits)); }
    constexpr uint32_t code() const { return bits >> 6 & 0xFFFFF; }          // syscall, break
};

// Calls f with the constant that is equal to n, which is below Count:  with<16>(dest, [&](auto d) { put<decltype(d)::value>(...); });
template <unsigned Count, class F> inline void with(unsigned n, F&& f) {
    [&]<unsigned... I>(std::integer_sequence<unsigned, I...>) {
        (void)((n == I && (f(std::integral_constant<unsigned, I>{}), true)) || ...);
    }(std::make_integer_sequence<unsigned, Count>{});
}

// Guest time in cycles, by the numbers of the recompiler (src/legacy/mips/emit/flow_cost.cpp): one, and more for the multiplier and the divider. Whoever interprets a function must come to the same time.
constexpr unsigned cost(Profile profile, Word w) {
    struct Row { uint8_t multiply, divide, multiply64, divide64; };
    constexpr Row rows[unsigned(Profile::count)] = {{1, 1, 1, 1}, {9, 36, 1, 1}, {9, 36, 1, 1}, {5, 37, 8, 69}, {4, 37, 1, 1}, {5, 36, 1, 1}, {1, 1, 1, 1}};          // in the order of Profile
    if (w.op() != 0x00 && w.op() != 0x1C) return 1;
    const Row& row = rows[unsigned(profile)];
    const bool allegrex = profile == Profile::allegrex;
    if (w.op() == 0x1C) {
        if (profile != Profile::r5900) return 1;
        switch (w.function()) {
        case 0x00: case 0x01: case 0x18: case 0x19: case 0x20: case 0x21: return row.multiply;           // madd, maddu, mult1, multu1, madd1, maddu1
        case 0x1A: case 0x1B: return row.divide;
        default: return 1;
        }
    }
    switch (w.function()) {
    case 0x18: case 0x19: return row.multiply;
    case 0x1A: case 0x1B: return row.divide;
    case 0x1C: case 0x1D: return allegrex ? row.multiply : row.multiply64;                               // madd, maddu there; dmult, dmultu
    case 0x1E: case 0x1F: return row.divide64;
    case 0x2E: case 0x2F: return allegrex ? row.multiply : 1;                                             // msub, msubu there; dsub, dsubu
    default: return 1;
    }
}

}  // namespace nue::legacy::mips::interp
