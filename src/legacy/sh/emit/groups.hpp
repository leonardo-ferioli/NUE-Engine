// The groups of instructions, each in a file of its own. A group writes the instruction and returns true, or returns false without writing anything when it is not one of its own.
// translate() asks them in this order and reports the instruction as a problem when nobody knows it.
#pragma once

#include "emit/unit.hpp"

namespace nue::legacy::sh::recomp {

bool emit_integer(Unit& unit, const Instruction& i);          // integer.cpp    moves between registers, arithmetic, logic, shifts, comparisons, products, division steps
bool emit_memory(Unit& unit, const Instruction& i);           // memory.cpp     loads and stores of general registers, literals, mova, tas, mac, the forms with GBR, movca, cache instructions
bool emit_system(Unit& unit, const Instruction& i);           // system.cpp     ldc, stc, lds, sts of everything but FPSCR and FPUL, clrt, sett, clrs, sets, clrmac, ldtlb, nop
bool emit_fpu(Unit& unit, const Instruction& i);              // fpu.cpp        moves, arithmetic, comparisons, conversions of the SH-4, FPSCR and FPUL
bool emit_vector(Unit& unit, const Instruction& i);           // vector.cpp     fipr, ftrv, fsca, fsrra

// One instruction that is not a branch, trapa, sleep or pref: those are the driver's (flow_function.hpp), which knows the label that comes after them.
void translate(Unit& unit, const Instruction& i);             // function.cpp

// The files of the output. False when one cannot be written.
bool write_output(const Program& program, const Config& config, const Analysis& analysis, Problems& problems);       // output.cpp

}  // namespace nue::legacy::sh::recomp
