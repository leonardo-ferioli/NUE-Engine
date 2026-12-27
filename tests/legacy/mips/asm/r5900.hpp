// The whole-number instructions that only the Emotion Engine has, for the Assembler of assembler.hpp: each function appends one, with the operands in the order that assemblers write them.
//
//   using namespace nue::legacy::mips::test;
//   ee::lq(a, t0, 0, a0);                    lq t0, 0(a0)
//   ee::paddw(a, v0, t0, t1);                paddw v0, t0, t1
//   ee::psllvw(a, v0, t0, t1);               psllvw v0, t0, t1      the value, then the amounts
//   ee::psllh(a, v0, t0, 3);                 psllh v0, t0, 3
//   ee::mult(a, v0, t0, t1);                 mult v0, t0, t1        with zero as the first, what every MIPS has
#pragma once

#include "mips/asm/assembler.hpp"

namespace nue::legacy::mips::test::ee {

inline constexpr unsigned kMmi = 0x1C, kMmi0 = 0x08, kMmi1 = 0x28, kMmi2 = 0x09, kMmi3 = 0x29;

// ---- outside the group of the parallel ones
inline void lq(Assembler& a, Reg rt, int32_t o, Reg b) { a.op_i(0x1E, b, rt, o); }
inline void sq(Assembler& a, Reg rt, int32_t o, Reg b) { a.op_i(0x1F, b, rt, o); }
inline void mult(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(0, rs, rt, rd, 0, 0x18); }
inline void multu(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(0, rs, rt, rd, 0, 0x19); }
inline void mfsa(Assembler& a, Reg rd) { a.op_r(0, zero, zero, rd, 0, 0x28); }
inline void mtsa(Assembler& a, Reg rs) { a.op_r(0, rs, zero, zero, 0, 0x29); }
inline void mtsab(Assembler& a, Reg rs, int32_t imm) { a.op_i(0x01, rs, Reg(0x18), imm); }
inline void mtsah(Assembler& a, Reg rs, int32_t imm) { a.op_i(0x01, rs, Reg(0x19), imm); }

// ---- the second multiplier, and multiplication that adds
inline void madd(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, rd, 0, 0x00); }
inline void maddu(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, rd, 0, 0x01); }
inline void madd1(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, rd, 0, 0x20); }
inline void maddu1(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, rd, 0, 0x21); }
inline void mult1(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, rd, 0, 0x18); }
inline void multu1(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, rd, 0, 0x19); }
inline void div1(Assembler& a, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, zero, 0, 0x1A); }
inline void divu1(Assembler& a, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, zero, 0, 0x1B); }
inline void mfhi1(Assembler& a, Reg rd) { a.op_r(kMmi, zero, zero, rd, 0, 0x10); }
inline void mthi1(Assembler& a, Reg rs) { a.op_r(kMmi, rs, zero, zero, 0, 0x11); }
inline void mflo1(Assembler& a, Reg rd) { a.op_r(kMmi, zero, zero, rd, 0, 0x12); }
inline void mtlo1(Assembler& a, Reg rs) { a.op_r(kMmi, rs, zero, zero, 0, 0x13); }
inline void plzcw(Assembler& a, Reg rd, Reg rs) { a.op_r(kMmi, rs, zero, rd, 0, 0x04); }

// ---- 128 bits. The number is the one of the processor's table: the function of the group, then the place inside it
#define NUE_EE_TWO(name, group, sub) inline void name(Assembler& a, Reg rd, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, rd, sub, group); }
#define NUE_EE_ONE(name, group, sub) inline void name(Assembler& a, Reg rd, Reg rt) { a.op_r(kMmi, zero, rt, rd, sub, group); }
#define NUE_EE_AMOUNTS(name, group, sub) inline void name(Assembler& a, Reg rd, Reg rt, Reg rs) { a.op_r(kMmi, rs, rt, rd, sub, group); }
#define NUE_EE_AMOUNT(name, function) inline void name(Assembler& a, Reg rd, Reg rt, unsigned sa) { a.op_r(kMmi, zero, rt, rd, sa, function); }
#define NUE_EE_DIVIDE(name, group, sub) inline void name(Assembler& a, Reg rs, Reg rt) { a.op_r(kMmi, rs, rt, zero, sub, group); }
#define NUE_EE_FROM(name, group, sub) inline void name(Assembler& a, Reg rd) { a.op_r(kMmi, zero, zero, rd, sub, group); }
#define NUE_EE_TO(name, group, sub) inline void name(Assembler& a, Reg rs) { a.op_r(kMmi, rs, zero, zero, sub, group); }

NUE_EE_TWO(paddw, kMmi0, 0x00) NUE_EE_TWO(psubw, kMmi0, 0x01) NUE_EE_TWO(pcgtw, kMmi0, 0x02) NUE_EE_TWO(pmaxw, kMmi0, 0x03)
NUE_EE_TWO(paddh, kMmi0, 0x04) NUE_EE_TWO(psubh, kMmi0, 0x05) NUE_EE_TWO(pcgth, kMmi0, 0x06) NUE_EE_TWO(pmaxh, kMmi0, 0x07)
NUE_EE_TWO(paddb, kMmi0, 0x08) NUE_EE_TWO(psubb, kMmi0, 0x09) NUE_EE_TWO(pcgtb, kMmi0, 0x0A)
NUE_EE_TWO(paddsw, kMmi0, 0x10) NUE_EE_TWO(psubsw, kMmi0, 0x11) NUE_EE_TWO(pextlw, kMmi0, 0x12) NUE_EE_TWO(ppacw, kMmi0, 0x13)
NUE_EE_TWO(paddsh, kMmi0, 0x14) NUE_EE_TWO(psubsh, kMmi0, 0x15) NUE_EE_TWO(pextlh, kMmi0, 0x16) NUE_EE_TWO(ppach, kMmi0, 0x17)
NUE_EE_TWO(paddsb, kMmi0, 0x18) NUE_EE_TWO(psubsb, kMmi0, 0x19) NUE_EE_TWO(pextlb, kMmi0, 0x1A) NUE_EE_TWO(ppacb, kMmi0, 0x1B)
NUE_EE_ONE(pext5, kMmi0, 0x1E) NUE_EE_ONE(ppac5, kMmi0, 0x1F)

NUE_EE_ONE(pabsw, kMmi1, 0x01) NUE_EE_TWO(pceqw, kMmi1, 0x02) NUE_EE_TWO(pminw, kMmi1, 0x03) NUE_EE_TWO(padsbh, kMmi1, 0x04)
NUE_EE_ONE(pabsh, kMmi1, 0x05) NUE_EE_TWO(pceqh, kMmi1, 0x06) NUE_EE_TWO(pminh, kMmi1, 0x07) NUE_EE_TWO(pceqb, kMmi1, 0x0A)
NUE_EE_TWO(padduw, kMmi1, 0x10) NUE_EE_TWO(psubuw, kMmi1, 0x11) NUE_EE_TWO(pextuw, kMmi1, 0x12)
NUE_EE_TWO(padduh, kMmi1, 0x14) NUE_EE_TWO(psubuh, kMmi1, 0x15) NUE_EE_TWO(pextuh, kMmi1, 0x16)
NUE_EE_TWO(paddub, kMmi1, 0x18) NUE_EE_TWO(psubub, kMmi1, 0x19) NUE_EE_TWO(pextub, kMmi1, 0x1A) NUE_EE_TWO(qfsrv, kMmi1, 0x1B)

NUE_EE_TWO(pmaddw, kMmi2, 0x00) NUE_EE_AMOUNTS(psllvw, kMmi2, 0x02) NUE_EE_AMOUNTS(psrlvw, kMmi2, 0x03) NUE_EE_TWO(pmsubw, kMmi2, 0x04)
NUE_EE_FROM(pmfhi, kMmi2, 0x08) NUE_EE_FROM(pmflo, kMmi2, 0x09) NUE_EE_TWO(pinth, kMmi2, 0x0A)
NUE_EE_TWO(pmultw, kMmi2, 0x0C) NUE_EE_DIVIDE(pdivw, kMmi2, 0x0D) NUE_EE_TWO(pcpyld, kMmi2, 0x0E)
NUE_EE_TWO(pmaddh, kMmi2, 0x10) NUE_EE_TWO(phmadh, kMmi2, 0x11) NUE_EE_TWO(pand, kMmi2, 0x12) NUE_EE_TWO(pxor, kMmi2, 0x13)
NUE_EE_TWO(pmsubh, kMmi2, 0x14) NUE_EE_TWO(phmsbh, kMmi2, 0x15)
NUE_EE_ONE(pexeh, kMmi2, 0x1A) NUE_EE_ONE(prevh, kMmi2, 0x1B) NUE_EE_TWO(pmulth, kMmi2, 0x1C) NUE_EE_DIVIDE(pdivbw, kMmi2, 0x1D)
NUE_EE_ONE(pexew, kMmi2, 0x1E) NUE_EE_ONE(prot3w, kMmi2, 0x1F)

NUE_EE_TWO(pmadduw, kMmi3, 0x00) NUE_EE_AMOUNTS(psravw, kMmi3, 0x03) NUE_EE_TO(pmthi, kMmi3, 0x08) NUE_EE_TO(pmtlo, kMmi3, 0x09)
NUE_EE_TWO(pinteh, kMmi3, 0x0A) NUE_EE_TWO(pmultuw, kMmi3, 0x0C) NUE_EE_DIVIDE(pdivuw, kMmi3, 0x0D) NUE_EE_TWO(pcpyud, kMmi3, 0x0E)
NUE_EE_TWO(por, kMmi3, 0x12) NUE_EE_TWO(pnor, kMmi3, 0x13) NUE_EE_ONE(pexch, kMmi3, 0x1A) NUE_EE_ONE(pcpyh, kMmi3, 0x1B) NUE_EE_ONE(pexcw, kMmi3, 0x1E)

NUE_EE_FROM(pmfhl_lw, 0x30, 0) NUE_EE_FROM(pmfhl_uw, 0x30, 1) NUE_EE_FROM(pmfhl_slw, 0x30, 2) NUE_EE_FROM(pmfhl_lh, 0x30, 3) NUE_EE_FROM(pmfhl_sh, 0x30, 4)
NUE_EE_TO(pmthl_lw, 0x31, 0)
NUE_EE_AMOUNT(psllh, 0x34) NUE_EE_AMOUNT(psrlh, 0x36) NUE_EE_AMOUNT(psrah, 0x37) NUE_EE_AMOUNT(psllw, 0x3C) NUE_EE_AMOUNT(psrlw, 0x3E) NUE_EE_AMOUNT(psraw, 0x3F)

#undef NUE_EE_TWO
#undef NUE_EE_ONE
#undef NUE_EE_AMOUNTS
#undef NUE_EE_AMOUNT
#undef NUE_EE_DIVIDE
#undef NUE_EE_FROM
#undef NUE_EE_TO

}  // namespace nue::legacy::mips::test::ee
