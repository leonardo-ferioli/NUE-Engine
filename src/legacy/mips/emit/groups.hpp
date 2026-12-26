// The groups of instructions, each in a file of its own. A group writes the instruction and returns true, or returns false without writing anything when it is not one of its own.
// translate() asks them in this order and reports the instruction as a problem when nobody knows it.
#pragma once

#include "emit/unit.hpp"

namespace nue::legacy::mips::recomp {

bool emit_integer(Unit& unit, const Instruction& i);          // integer.cpp    arithmetic, logic, shifts, comparisons, lui, movz/movn; 32 and 64 bits
bool emit_muldiv(Unit& unit, const Instruction& i);           // muldiv.cpp     mult, div and their forms, hi, lo
bool emit_memory(Unit& unit, const Instruction& i);           // memory.cpp     loads and stores of general registers, lwl/lwr and family, ll/sc, cache, sync, pref
bool emit_system(Unit& unit, const Instruction& i);           // system.cpp     coprocessor 0, syscall, break, traps, ei, di
bool emit_gte(Unit& unit, const Instruction& i);              // gte.cpp        r3000a: the geometry engine
bool emit_fpu_vr4300(Unit& unit, const Instruction& i);       // fpu_vr4300.cpp coprocessor 1 of the Nintendo 64: singles, doubles, FR
bool emit_fpu_allegrex(Unit& unit, const Instruction& i);     // fpu_allegrex.cpp
bool emit_fpu_r5900(Unit& unit, const Instruction& i);        // fpu_r5900.cpp  singles that are not IEEE, the accumulator
bool emit_r5900(Unit& unit, const Instruction& i);            // r5900.cpp      lq, sq, the second multiplier, sa
bool emit_mmi(Unit& unit, const Instruction& i);              // mmi.cpp        parallel integer operations
bool emit_vu0(Unit& unit, const Instruction& i);              // vu0.cpp        coprocessor 2 of the PlayStation 2
bool emit_allegrex(Unit& unit, const Instruction& i);         // allegrex.cpp   ext, ins, seb, clz, min, rotr, madd, ...
bool emit_vfpu(Unit& unit, const Instruction& i);             // vfpu.cpp       the PSP's vector unit; keeps the prefixes it has seen in the unit's function

// The condition of a conditional branch as a C++ expression of type bool, false when the group does not know the branch. The driver evaluates it before the delay slot.
bool condition_integer(Unit& unit, const Instruction& i, std::string* out);       // integer.cpp
bool condition_fpu(Unit& unit, const Instruction& i, std::string* out);           // fpu_condition.cpp: bc1f, bc1t and their likely forms, every profile
bool condition_vu0(Unit& unit, const Instruction& i, std::string* out);           // vu0.cpp: bc2f, bc2t
bool condition_vfpu(Unit& unit, const Instruction& i, std::string* out);          // vfpu.cpp: bvf, bvt

// One instruction that is not a branch or jump.
void translate(Unit& unit, const Instruction& i);             // function.cpp

// The files of the output. False when one cannot be written.
bool write_output(const Program& program, const Config& config, const Analysis& analysis, Problems& problems);       // output.cpp

}  // namespace nue::legacy::mips::recomp
