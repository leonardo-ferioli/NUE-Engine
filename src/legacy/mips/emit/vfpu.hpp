// What the files of the PSP's vector unit share (vfpu.cpp, vfpu_vector.cpp, vfpu_matrix.cpp, vfpu_memory.cpp, vfpu_prefix.cpp): the fields of an instruction, how registers become text, and the prefixes.
//
// An instruction becomes one statement that names the elements of the register file it touches, as constants:
//
//   ops::vfpu::put(ctx, ops::vfpu::vadd(3, ops::vfpu::get(ctx, 32, 33, 34), ops::vfpu::get(ctx, 48, 49, 50)), 16, 17, 18);          vadd.t C100, C200, C300
//
// Its operands are read before anything is written, so a destination that overlaps them does no harm. With a prefix, one more argument: Prefix{...} when the recompiler knows all of it, take_prefix(ctx, ...) when it may be
// waiting in the control registers.
#pragma once

#include "emit/groups.hpp"
#include "nue_legacy/mips/ops/vfpu_prefix.hpp"

namespace nue::legacy::mips::recomp::vfpu {

// ---- fields
inline unsigned vd(const Instruction& i) { return i.word & 127; }
inline unsigned vs(const Instruction& i) { return i.word >> 8 & 127; }
inline unsigned vt(const Instruction& i) { return i.word >> 16 & 127; }
inline unsigned size(const Instruction& i) { return 1 + (i.word >> 7 & 1) + (i.word >> 14 & 2); }        // 1 single, 2 pair, 3 triple, 4 quad

// ---- text
std::string get(unsigned reg, unsigned n);                                                                // ops::vfpu::get(ctx, 32, 33, 34)
std::string get_matrix(unsigned reg, unsigned n);                                                         // ops::vfpu::Matrix{{get, get, get}}
void put(Unit& unit, const std::string& result, unsigned reg, unsigned n);                                // one statement
inline std::string element(unsigned reg) { return "ctx.v[" + std::to_string(ops::vfpu::elements(reg, 1).e[0]) + "]"; }                        // of a single

// Whether the function chooses a rounding mode for coprocessor 1. The vector unit does not follow it, so in such a function what rounds is written with a Nearest around it.
bool chooses_rounding(const Unit& unit);
// A statement that rounds: { const ops::vfpu::Nearest nearest_(ctx); ... } where the function chooses a mode, the statement alone elsewhere.
void put_rounded(Unit& unit, const std::string& result, unsigned reg, unsigned n);

// ---- prefixes: vfpu_prefix.cpp
// The last argument of the operation for the instruction `i`: "" when no prefix is in force. It uses them up.
std::string prefix(const Unit& unit, const Instruction& i);
bool emit_prefix(Unit& unit, const Instruction& i);                                                       // vpfxs, vpfxt, vpfxd
void forget_prefixes(Unit& unit, const Instruction& i);                                                   // for vsync and vflush, which only use them up

// ---- groups
bool emit_vector(Unit& unit, const Instruction& i);                                                       // vfpu_vector.cpp: opcodes 0x18, 0x19, 0x1B, 0x34, and viim and vfim of 0x37
bool emit_matrix(Unit& unit, const Instruction& i);                                                       // vfpu_matrix.cpp: 0x3C
bool emit_moves(Unit& unit, const Instruction& i);                                                        // vfpu_memory.cpp: 0x12, loads and stores, vmfvc and vmtvc

}  // namespace nue::legacy::mips::recomp::vfpu
