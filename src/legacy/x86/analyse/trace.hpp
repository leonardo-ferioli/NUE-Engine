// What a register holds when a jump is reached, read backwards over the instructions that lead there: which values the index of a switch can have, and whether it was
// looked up in a table of bytes first.
#pragma once
#include "analyse/decode.hpp"

#include <vector>

namespace nue::legacy::x86::tool {

// The register is sign * x + offset.
struct Trace {
    uint32_t sign = 1;                                  // 1, or 0xFFFFFFFF behind a neg
    uint32_t offset = 0;
    // What comparisons and masks say of x
    static constexpr uint32_t kUnbounded = 0xFFFFFFFF;
    uint32_t low = 0, high = kUnbounded;
    size_t since = 0;                                   // the instruction that bounds it, counted in `before`: who jumps in behind it was not asked
    // or: x was read from memory, at [index * bits / 8 + table], by the instruction `loaded`. 0: it was not
    unsigned bits = 0;
    uint32_t table = 0;
    ZydisRegister index = ZYDIS_REGISTER_NONE;
    size_t loaded = 0;

    bool bounded() const { return high != kUnbounded; }
    uint32_t value(uint32_t x) const { return sign * x + offset; }
};

// `before`: instructions in the order in which they run; the last one leads to `jump`. The first `end` of them are read, from the last one back.
Trace trace(const Program& program, const std::vector<Insn>& before, size_t end, uint32_t jump, ZydisRegister r);

// [r + table] with a byte there, or [r * 4 + table] with a word of 32 bits: fills bits, table and index.
bool reads_table(const Program& program, const ZydisDecodedOperand& o, Trace& t);

}  // namespace nue::legacy::x86::tool
