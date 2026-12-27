// The whole-number instructions that only the PSP has, or has in another place than MIPS32, for the Assembler of assembler.hpp. Each function appends one, with the operands in the order that assemblers write them.
//
//   using namespace nue::legacy::mips::test;
//   allegrex::ext(a, v0, a0, 4, 8);              ext v0, a0, 4, 8        bits 4 to 11
//   allegrex::ins(a, v0, a0, 4, 8);              ins v0, a0, 4, 8        the low 8 bits of a0 go to bits 4 to 11 of v0
//   allegrex::rotr(a, v0, a0, 3);                rotr v0, a0, 3
#pragma once

#include "mips/asm/assembler.hpp"

namespace nue::legacy::mips::test::allegrex {

inline void ext(Assembler& a, Reg rt, Reg rs, unsigned lsb, unsigned size) { a.op_r(0x1F, rs, rt, Reg(size - 1), lsb, 0x00); }
inline void ins(Assembler& a, Reg rt, Reg rs, unsigned lsb, unsigned size) { a.op_r(0x1F, rs, rt, Reg(lsb + size - 1), lsb, 0x04); }
inline void ins_to(Assembler& a, Reg rt, Reg rs, unsigned lsb, unsigned msb) { a.op_r(0x1F, rs, rt, Reg(msb), lsb, 0x04); }          // as the word has it: msb may lie below lsb
inline void wsbh(Assembler& a, Reg rd, Reg rt) { a.op_r(0x1F, zero, rt, rd, 0x02, 0x20); }
inline void wsbw(Assembler& a, Reg rd, Reg rt) { a.op_r(0x1F, zero, rt, rd, 0x03, 0x20); }
inline void seb(Assembler& a, Reg rd, Reg rt) { a.op_r(0x1F, zero, rt, rd, 0x10, 0x20); }
inline void bitrev(Assembler& a, Reg rd, Reg rt) { a.op_r(0x1F, zero, rt, rd, 0x14, 0x20); }
inline void seh(Assembler& a, Reg rd, Reg rt) { a.op_r(0x1F, zero, rt, rd, 0x18, 0x20); }
inline void rotr(Assembler& a, Reg rd, Reg rt, unsigned sa) { a.op_r(0, Reg(1), rt, rd, sa, 0x02); }
inline void rotrv(Assembler& a, Reg rd, Reg rt, Reg rs) { a.op_r(0, rs, rt, rd, 1, 0x06); }
inline void clz(Assembler& a, Reg rd, Reg rs) { a.op_r(0, rs, zero, rd, 0, 0x16); }
inline void clo(Assembler& a, Reg rd, Reg rs) { a.op_r(0, rs, zero, rd, 0, 0x17); }
inline void madd(Assembler& a, Reg rs, Reg rt) { a.op_r(0, rs, rt, zero, 0, 0x1C); }
inline void maddu(Assembler& a, Reg rs, Reg rt) { a.op_r(0, rs, rt, zero, 0, 0x1D); }
inline void msub(Assembler& a, Reg rs, Reg rt) { a.op_r(0, rs, rt, zero, 0, 0x2E); }
inline void msubu(Assembler& a, Reg rs, Reg rt) { a.op_r(0, rs, rt, zero, 0, 0x2F); }
inline void max(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(0, rs, rt, rd, 0, 0x2C); }
inline void min(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(0, rs, rt, rd, 0, 0x2D); }

}  // namespace nue::legacy::mips::test::allegrex
