// What the files of coprocessor 2 share (vu0.cpp, vu0_vector.cpp, vu0_flags.cpp): the fields of an instruction as the vector unit names them, and how its registers are written.
#pragma once

#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp::vu0 {

inline unsigned dest(const Instruction& i) { return i.word >> 21 & 15; }                 // 8 is lane x, 4 y, 2 z, 1 w
inline unsigned lane_of_fs(const Instruction& i) { return i.word >> 21 & 3; }            // of the instructions that take one lane: 0 is x
inline unsigned lane_of_ft(const Instruction& i) { return i.word >> 23 & 3; }

inline std::string number(unsigned n) { return std::to_string(n); }
inline std::string vf(unsigned n) { return "ctx.vf[" + number(n) + "]"; }
inline std::string lane(unsigned n, unsigned of) { return vf(n) + ".u32[" + number(of) + "]"; }
inline std::string vi(unsigned n) { return "ctx.vi[" + number(n & 15) + "]"; }           // sixteen of them: the field is one bit longer

// The vector operations have two tables with the same order: the first by the function field, the second, for functions 0x3C to 0x3F, by the sa field and the last two bits. Where the first writes a register, the
// second writes the accumulator.
struct Operation {
    bool second = false;
    unsigned index = 0;
    explicit Operation(const Instruction& i) : second(i.function() >= 0x3C), index(second ? i.sa() << 2 | (i.function() & 3) : i.function()) {}
    // One of the sums and products, which replace the MAC flags and bits 0 to 3 of status
    bool sums() const { return index < 0x10 || (index >= 0x18 && index <= 0x1C) || index == 0x1E || (index >= 0x20 && index <= 0x2A) || (index >= 0x2C && index <= 0x2E); }
};
inline bool vector_operation(const Instruction& i) { return i.valid && i.op() == 0x12 && i.rs() >= 16; }

bool emit_vector(Unit& unit, const Instruction& i);                                      // vu0_vector.cpp: what calculates on four lanes, the divider, conversions, moves between lanes

// Whether somebody may see the MAC flags, or bits 0 to 3 of status, as the instruction `i` leaves them: vu0_flags.cpp.
bool flags_are_seen(const Unit& unit, const Instruction& i);

}  // namespace nue::legacy::mips::recomp::vu0
