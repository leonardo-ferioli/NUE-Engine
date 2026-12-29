// The words that these tests ask about: every encoding of Advanced SIMD and crypto there is, by the classes of ARM's manual (DDI 0487, C4.1), with v1 and v2 as operands
// and v0 as the result; and a selection of them, no form left out but not every shift and every lane, that the guest is made of.
#pragma once
#include "a64/insn.hpp"
#include "a64/vector/model.hpp"

#include <vector>

namespace vector_test {

inline constexpr uint32_t kRet = 0xD65F03C0, kFirst = 0x1000;               // a function each: the word, and ret

// Also those that are no instruction.
template <class F> void every_encoding(const F& f) {
    const auto both = [&](uint32_t vector, uint32_t scalar) {               // of the classes with a U bit and a size
        for (uint32_t u = 0; u < 2; ++u) for (uint32_t size = 0; size < 4; ++size) {
            for (uint32_t q = 0; q < 2; ++q) f(vector | q << 30 | u << 29 | size << 22);
            f(scalar | u << 29 | size << 22);
        }
    };
    constexpr uint32_t kTwo = 1 << 5, kThree = 2 << 16 | kTwo;              // n is 1, m is 2, d is 0
    for (uint32_t op = 0; op < 32; ++op) {
        both(0x0E200400 | kThree | op << 11, 0x5E200400 | kThree | op << 11);
        both(0x0E200800 | kTwo | op << 12, 0x5E200800 | kTwo | op << 12);
        both(0x0E300800 | kTwo | op << 12, 0x5E300800 | kTwo | op << 12);
        f(0x4E280800 | kTwo | op << 12);
        f(0x5E280800 | kTwo | op << 12);
    }
    for (uint32_t op = 0; op < 16; ++op) both(0x0E200000 | kThree | op << 12, 0x5E200000 | kThree | op << 12);
    for (uint32_t op = 0; op < 8; ++op) f(0x5E000000 | kThree | op << 12);
    for (uint32_t q = 0; q < 2; ++q) {
        for (uint32_t which = 0; which < 16; ++which) {
            for (uint32_t field = 0; field < 32; ++field) for (uint32_t op = 0; op < 2; ++op) f(0x0E000400 | kTwo | q << 30 | op << 29 | field << 16 | which << 11);
            f(0x2E000000 | kThree | q << 30 | which << 11);
        }
        for (uint32_t size = 0; size < 4; ++size) for (uint32_t op = 0; op < 8; ++op) f(0x0E000800 | kThree | q << 30 | size << 22 | op << 12);
        for (uint32_t op = 0; op < 8; ++op) f(0x0E000000 | kThree | q << 30 | op << 12);
        for (uint32_t op = 0; op < 2; ++op) for (uint32_t mode = 0; mode < 32; ++mode) for (const uint32_t eight : {0x00u, 0x01u, 0x80u, 0xFFu, 0x5Au, 0x70u, 0x3Fu})
            f(0x0F000400 | q << 30 | op << 29 | eight >> 5 << 16 | mode << 11 | (eight & 31) << 5);
    }
    for (uint32_t field = 0; field < 32; ++field) f(0x5E000400 | kTwo | field << 16);
    for (uint32_t u = 0; u < 2; ++u) for (uint32_t op = 0; op < 32; ++op) for (uint32_t field = 0; field < 128; ++field) {
        if (field >= 8) for (uint32_t q = 0; q < 2; ++q) f(0x0F000400 | kTwo | q << 30 | u << 29 | field << 16 | op << 11);
        f(0x5F000400 | kTwo | u << 29 | field << 16 | op << 11);
    }
    for (uint32_t op = 0; op < 16; ++op) for (uint32_t lane = 0; lane < 8; ++lane) {
        const uint32_t rest = kThree | (lane & 3) << 20 | op << 12 | (lane >> 2) << 11;
        for (uint32_t u = 0; u < 2; ++u) for (uint32_t size = 0; size < 4; ++size) {
            if ((lane & 1) && size != 1) continue;                          // there the bit belongs to the number of the register, and would say v18
            for (uint32_t q = 0; q < 2; ++q) f(0x0F000000 | rest | q << 30 | u << 29 | size << 22);
            f(0x5F000000 | rest | u << 29 | size << 22);
        }
    }
    // Structures: the address in x2, the distance to go on in x3 or, as 31, the length of what moved. v31 is the first register of some.
    for (uint32_t q = 0; q < 2; ++q) for (uint32_t load = 0; load < 2; ++load) for (const uint32_t on : {0u, 1u << 23 | 31u << 16, 1u << 23 | 3u << 16}) {
        const uint32_t common = q << 30 | load << 22 | on | 2 << 5 | (on >> 16 & 1 ? 31 : 0);
        for (uint32_t size = 0; size < 4; ++size) for (uint32_t op = 0; op < 16; ++op) {
            f(0x0C000000 | common | op << 12 | size << 10);
            f(0x0D000000 | common | op << 12 | size << 10);
            f(0x0D200000 | common | op << 12 | size << 10);
        }
    }
}

inline uint32_t bits(uint32_t word, int high, int low) { return word >> low & ((2u << (high - low)) - 1); }
inline bool allocated(uint32_t word) {
    State s{};
    s.x[2] = 16;
    return step(word, s);
}
inline bool shifts_by_number(uint32_t word) { return (bits(word, 28, 24) == 0x0F || bits(word, 28, 24) == 0x1F) && bits(word, 10, 10) && bits(word, 22, 19); }
// Is it one of the guest's? A shift by 1, by half a lane, by all of it and one less; the first and the last lane of the copies, and one between.
inline bool chosen(uint32_t word) {
    const uint32_t group = bits(word, 28, 24);
    if (shifts_by_number(word)) {
        const uint32_t field = bits(word, 22, 16), width = field < 16 ? 8 : field < 32 ? 16 : field < 64 ? 32 : 64, by = field - width;
        return by == 0 || by == 1 || by == width / 2 + 1 || by == width - 1;
    }
    if (bits(word, 31, 21) == 0x270 || bits(word, 31, 21) == 0x070 || bits(word, 31, 21) == 0x370) {
        if (!bits(word, 10, 10) || (bits(word, 15, 11) & 0x10)) return true;                                       // a table, a permute
        const uint32_t field = bits(word, 20, 16), size = uint32_t(__builtin_ctz(field)), index = field >> (size + 1), last = (16u >> size) - 1;
        if (bits(word, 29, 29)) return (index == 0 || index == last / 2 + 1) && ((bits(word, 14, 11) & ((1u << size) - 1)) == 0) && (bits(word, 14, 11) >> size == last || bits(word, 14, 11) == 0);
        return index == 0 || index == last || index == last / 2;
    }
    if (group == 0x0D && bits(word, 23, 23) && bits(word, 15, 14) != 3) return bits(word, 30, 30) && (bits(word, 12, 12) || (bits(word, 15, 14) == 2 && bits(word, 10, 10)));    // single lanes that move the base
    return true;
}
struct Words { std::vector<uint32_t> here, without_row; };
// `without_row`: instructions of this processor that the table of instructions does not know, so that no translated function can have them. There are none.
inline const Words& words() {
    static const Words all = [] {
        Words w;
        every_encoding([&](uint32_t word) {
            if (!allocated(word) || !chosen(word)) return;
            if (!nue::legacy::arm::tool::a64::decode(0, word).valid()) { w.without_row.push_back(word); return; }
            // Now and then the result goes where an operand was.
            const bool structure = bits(word, 28, 24) == 0x0C || bits(word, 28, 24) == 0x0D;
            w.here.push_back(!structure && w.here.size() % 7 == 3 ? word | 1 : word);
        });
        return w;
    }();
    return all;
}

inline uint32_t hand_begins() { return (kFirst + uint32_t(words().here.size()) * 8 + 0xFFF) & ~0xFFFu; }       // where the guest has the functions of hand.cpp

// ---- what the lanes of the operands are
enum class Kind : uint8_t { Integers, FromIntegers, Halves, Singles, Doubles };
inline Kind kind(uint32_t word) {
    const uint32_t group = bits(word, 28, 24), five = bits(word, 15, 11), two = bits(word, 16, 12), four = bits(word, 15, 12);
    const bool u = bits(word, 29, 29), a = bits(word, 23, 23);
    const Kind wide = bits(word, 22, 22) ? Kind::Doubles : Kind::Singles;
    if ((group == 0x0E || group == 0x1E) && bits(word, 21, 21)) {
        if (bits(word, 10, 10)) return five >= 24 ? wide : Kind::Integers;
        if (!bits(word, 11, 11)) return Kind::Integers;
        if (bits(word, 20, 17) == 8) return two == 12 || two == 13 || two == 15 ? wide : Kind::Integers;
        if (bits(word, 20, 17) || two < 12 || (two >= 18 && two <= 20) || (two == 28 && a)) return Kind::Integers;
        if (two == 29 && !a) return Kind::FromIntegers;
        return two == 23 ? bits(word, 22, 22) ? Kind::Singles : Kind::Halves : wide;
    }
    if (group == 0x0F || group == 0x1F) {
        if (bits(word, 10, 10)) return !bits(word, 22, 19) || (five != 28 && five != 31) ? Kind::Integers : five == 28 ? Kind::FromIntegers : bits(word, 22, 22) ? Kind::Doubles : Kind::Singles;
        if (four == 9 || (!u && (four == 1 || four == 5))) return wide;
    }
    return Kind::Integers;
}

}  // namespace vector_test
