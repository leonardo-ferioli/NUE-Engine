// The Emotion Engine's floating point for the Assembler of assembler.hpp: what coprocessor 1 has beyond the plain operations, and coprocessor 2, vector unit 0 in macro mode. Each function appends one instruction.
//
//   using namespace nue::legacy::mips::test;
//   cop1::madd_s(a, 0, 1, 2);                      madd.s $f0, $f1, $f2
//   cop1::adda_s(a, 1, 2);                         adda.s $f1, $f2
//   vu0::vadd(a, vu0::xyz, 3, 1, 2);               vadd.xyz $vf3, $vf1, $vf2
//   vu0::vmulx(a, vu0::xyzw, 3, 1, 2);             vmulx.xyzw $vf3, $vf1, $vf2x
//   vu0::vmaddaw(a, vu0::xyzw, 1, 2);              vmaddaw.xyzw $ACC, $vf1, $vf2w
//   vu0::vdiv(a, 1, vu0::X, 2, vu0::W);            vdiv $Q, $vf1x, $vf2w
//   vu0::vlqi(a, vu0::xyzw, 3, 1);                 vlqi.xyzw $vf3, ($vi1++)
//   vu0::cfc2(a, v0, vu0::kStatus);                cfc2 $v0, $vi16
//   vu0::cfc2(a, zero, 1, vu0::wait);              cfc2.i $zero, $vi1
//
// Registers of the coprocessors are numbers; the order of the operands is the assembler's: result first.
#pragma once

#include "mips/asm/assembler.hpp"

namespace nue::legacy::mips::test {

// ---------------------------------------------------------------------------------------------------- coprocessor 1
namespace cop1 {
inline constexpr unsigned kSingle = 16, kWord = 20;
#define NUE_COP1_THREE(name, function) inline void name(Assembler& a, unsigned fd, unsigned fs, unsigned ft) { a.cop1(kSingle, ft, fs, fd, function); }
#define NUE_COP1_TWO(name, function) inline void name(Assembler& a, unsigned fd, unsigned fs) { a.cop1(kSingle, 0, fs, fd, function); }
#define NUE_COP1_PAIR(name, function) inline void name(Assembler& a, unsigned fs, unsigned ft) { a.cop1(kSingle, ft, fs, 0, function); }
NUE_COP1_THREE(add_s, 0x00) NUE_COP1_THREE(sub_s, 0x01) NUE_COP1_THREE(mul_s, 0x02) NUE_COP1_THREE(div_s, 0x03) NUE_COP1_THREE(rsqrt_s, 0x16)
NUE_COP1_THREE(madd_s, 0x1C) NUE_COP1_THREE(msub_s, 0x1D) NUE_COP1_THREE(max_s, 0x28) NUE_COP1_THREE(min_s, 0x29)
NUE_COP1_TWO(abs_s, 0x05) NUE_COP1_TWO(mov_s, 0x06) NUE_COP1_TWO(neg_s, 0x07) NUE_COP1_TWO(cvt_w_s, 0x24)
NUE_COP1_PAIR(adda_s, 0x18) NUE_COP1_PAIR(suba_s, 0x19) NUE_COP1_PAIR(mula_s, 0x1A) NUE_COP1_PAIR(madda_s, 0x1E) NUE_COP1_PAIR(msuba_s, 0x1F)
NUE_COP1_PAIR(c_f_s, 0x30) NUE_COP1_PAIR(c_eq_s, 0x32) NUE_COP1_PAIR(c_lt_s, 0x34) NUE_COP1_PAIR(c_le_s, 0x36)
#undef NUE_COP1_THREE
#undef NUE_COP1_TWO
#undef NUE_COP1_PAIR
inline void sqrt_s(Assembler& a, unsigned fd, unsigned ft) { a.cop1(kSingle, ft, 0, fd, 0x04); }                          // the operand is in the place of ft
inline void cvt_s_w(Assembler& a, unsigned fd, unsigned fs) { a.cop1(kWord, 0, fs, fd, 0x20); }
inline void bc1fl(Assembler& a, Assembler::Label l) { a.branch(0x11, Reg(0x08), Reg(0x02), l); }
inline void bc1tl(Assembler& a, Assembler::Label l) { a.branch(0x11, Reg(0x08), Reg(0x03), l); }
}  // namespace cop1

// ---------------------------------------------------------------------------------------------------- coprocessor 2
namespace vu0 {

enum Dest : unsigned { none = 0, w = 1, z = 2, zw = 3, y = 4, yw = 5, yz = 6, yzw = 7, x = 8, xw = 9, xz = 10, xzw = 11, xy = 12, xyw = 13, xyz = 14, xyzw = 15 };
enum Lane : unsigned { X = 0, Y = 1, Z = 2, W = 3 };
enum Control : unsigned { kStatus = 16, kMac = 17, kClip = 18, kR = 20, kI = 21, kQ = 22, kTpc = 26, kStart0 = 27, kReset = 28, kRunning = 29, kStart1 = 31 };
enum Interlock : unsigned { at_once = 0, wait = 1 };

// ---- moves, memory, branches
inline void move(Assembler& a, unsigned what, Reg rt, unsigned number, Interlock i) { a.word(0x12u << 26 | what << 21 | unsigned(rt) << 16 | number << 11 | i); }
inline void qmfc2(Assembler& a, Reg rt, unsigned vf, Interlock i = at_once) { move(a, 0x01, rt, vf, i); }
inline void cfc2(Assembler& a, Reg rt, unsigned vi, Interlock i = at_once) { move(a, 0x02, rt, vi, i); }
inline void qmtc2(Assembler& a, Reg rt, unsigned vf, Interlock i = at_once) { move(a, 0x05, rt, vf, i); }
inline void ctc2(Assembler& a, Reg rt, unsigned vi, Interlock i = at_once) { move(a, 0x06, rt, vi, i); }
inline void lqc2(Assembler& a, unsigned vf, int32_t offset, Reg base) { a.op_i(0x36, base, Reg(vf), offset); }
inline void sqc2(Assembler& a, unsigned vf, int32_t offset, Reg base) { a.op_i(0x3E, base, Reg(vf), offset); }
inline void bc2f(Assembler& a, Assembler::Label l) { a.branch(0x12, Reg(0x08), Reg(0x00), l); }
inline void bc2t(Assembler& a, Assembler::Label l) { a.branch(0x12, Reg(0x08), Reg(0x01), l); }
inline void bc2fl(Assembler& a, Assembler::Label l) { a.branch(0x12, Reg(0x08), Reg(0x02), l); }
inline void bc2tl(Assembler& a, Assembler::Label l) { a.branch(0x12, Reg(0x08), Reg(0x03), l); }

// ---- the two tables: by the function, and by an index that is spread over the sa field and the last two bits
inline void first(Assembler& a, unsigned index, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { a.word(0x12u << 26 | 1u << 25 | dest << 21 | ft << 16 | fs << 11 | fd << 6 | index); }
inline void second(Assembler& a, unsigned index, unsigned dest, unsigned fs, unsigned ft) { a.word(0x12u << 26 | 1u << 25 | dest << 21 | ft << 16 | fs << 11 | index >> 2 << 6 | 0x3C | (index & 3)); }

// Sums and products: v<name> with a vector, x to w with one lane, q and i; with an a, to the accumulator. The numbers are the places of <name>x, <name>q, <name>i and <name>
#define NUE_VU0_SUMS(name, lanes, by_q, by_i, vector) \
    inline void name##x(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, lanes, dest, fd, fs, ft); } \
    inline void name##y(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, lanes + 1, dest, fd, fs, ft); } \
    inline void name##z(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, lanes + 2, dest, fd, fs, ft); } \
    inline void name##w(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, lanes + 3, dest, fd, fs, ft); } \
    inline void name##q(Assembler& a, unsigned dest, unsigned fd, unsigned fs) { first(a, by_q, dest, fd, fs, 0); } \
    inline void name##i(Assembler& a, unsigned dest, unsigned fd, unsigned fs) { first(a, by_i, dest, fd, fs, 0); } \
    inline void name(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, vector, dest, fd, fs, ft); } \
    inline void name##ax(Assembler& a, unsigned dest, unsigned fs, unsigned ft) { second(a, lanes, dest, fs, ft); } \
    inline void name##ay(Assembler& a, unsigned dest, unsigned fs, unsigned ft) { second(a, lanes + 1, dest, fs, ft); } \
    inline void name##az(Assembler& a, unsigned dest, unsigned fs, unsigned ft) { second(a, lanes + 2, dest, fs, ft); } \
    inline void name##aw(Assembler& a, unsigned dest, unsigned fs, unsigned ft) { second(a, lanes + 3, dest, fs, ft); } \
    inline void name##aq(Assembler& a, unsigned dest, unsigned fs) { second(a, by_q, dest, fs, 0); } \
    inline void name##ai(Assembler& a, unsigned dest, unsigned fs) { second(a, by_i, dest, fs, 0); } \
    inline void name##a(Assembler& a, unsigned dest, unsigned fs, unsigned ft) { second(a, vector, dest, fs, ft); }
NUE_VU0_SUMS(vadd, 0x00, 0x20, 0x22, 0x28)
NUE_VU0_SUMS(vsub, 0x04, 0x24, 0x26, 0x2C)
NUE_VU0_SUMS(vmadd, 0x08, 0x21, 0x23, 0x29)
NUE_VU0_SUMS(vmsub, 0x0C, 0x25, 0x27, 0x2D)
NUE_VU0_SUMS(vmul, 0x18, 0x1C, 0x1E, 0x2A)
#undef NUE_VU0_SUMS
inline void vopmsub(Assembler& a, unsigned fd, unsigned fs, unsigned ft) { first(a, 0x2E, xyz, fd, fs, ft); }
inline void vopmula(Assembler& a, unsigned fs, unsigned ft) { second(a, 0x2E, xyz, fs, ft); }

#define NUE_VU0_ORDER(name, lanes, by_i, vector) \
    inline void name##x(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, lanes, dest, fd, fs, ft); } \
    inline void name##y(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, lanes + 1, dest, fd, fs, ft); } \
    inline void name##z(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, lanes + 2, dest, fd, fs, ft); } \
    inline void name##w(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, lanes + 3, dest, fd, fs, ft); } \
    inline void name##i(Assembler& a, unsigned dest, unsigned fd, unsigned fs) { first(a, by_i, dest, fd, fs, 0); } \
    inline void name(Assembler& a, unsigned dest, unsigned fd, unsigned fs, unsigned ft) { first(a, vector, dest, fd, fs, ft); }
NUE_VU0_ORDER(vmax, 0x10, 0x1D, 0x2B)
NUE_VU0_ORDER(vmini, 0x14, 0x1F, 0x2F)
#undef NUE_VU0_ORDER

// ---- one operand. The result is ft
#define NUE_VU0_ONE(name, index) inline void name(Assembler& a, unsigned dest, unsigned ft, unsigned fs) { second(a, index, dest, fs, ft); }
NUE_VU0_ONE(vitof0, 0x10) NUE_VU0_ONE(vitof4, 0x11) NUE_VU0_ONE(vitof12, 0x12) NUE_VU0_ONE(vitof15, 0x13)
NUE_VU0_ONE(vftoi0, 0x14) NUE_VU0_ONE(vftoi4, 0x15) NUE_VU0_ONE(vftoi12, 0x16) NUE_VU0_ONE(vftoi15, 0x17)
NUE_VU0_ONE(vabs, 0x1D) NUE_VU0_ONE(vmove, 0x30) NUE_VU0_ONE(vmr32, 0x31)
NUE_VU0_ONE(vmfir, 0x3D)                                                                                                    // fs: an integer register
#undef NUE_VU0_ONE
inline void vclipw(Assembler& a, unsigned fs, unsigned ft) { second(a, 0x1F, xyz, fs, ft); }
inline void vnop(Assembler& a) { second(a, 0x2F, none, 0, 0); }

// ---- the divider, and what takes one lane
inline void vdiv(Assembler& a, unsigned fs, Lane s, unsigned ft, Lane t) { second(a, 0x38, unsigned(t) << 2 | s, fs, ft); }
inline void vsqrt(Assembler& a, unsigned ft, Lane t) { second(a, 0x39, unsigned(t) << 2, 0, ft); }
inline void vrsqrt(Assembler& a, unsigned fs, Lane s, unsigned ft, Lane t) { second(a, 0x3A, unsigned(t) << 2 | s, fs, ft); }
inline void vwaitq(Assembler& a) { second(a, 0x3B, none, 0, 0); }
inline void vmtir(Assembler& a, unsigned it, unsigned fs, Lane s) { second(a, 0x3C, s, fs, it); }
inline void vrnext(Assembler& a, unsigned dest, unsigned ft) { second(a, 0x40, dest, 0, ft); }
inline void vrget(Assembler& a, unsigned dest, unsigned ft) { second(a, 0x41, dest, 0, ft); }
inline void vrinit(Assembler& a, unsigned fs, Lane s) { second(a, 0x42, s, fs, 0); }
inline void vrxor(Assembler& a, unsigned fs, Lane s) { second(a, 0x43, s, fs, 0); }

// ---- the unit's data memory
inline void vlqi(Assembler& a, unsigned dest, unsigned ft, unsigned is) { second(a, 0x34, dest, is, ft); }
inline void vsqi(Assembler& a, unsigned dest, unsigned fs, unsigned it) { second(a, 0x35, dest, fs, it); }
inline void vlqd(Assembler& a, unsigned dest, unsigned ft, unsigned is) { second(a, 0x36, dest, is, ft); }
inline void vsqd(Assembler& a, unsigned dest, unsigned fs, unsigned it) { second(a, 0x37, dest, fs, it); }
inline void vilwr(Assembler& a, Dest one, unsigned it, unsigned is) { second(a, 0x3E, one, is, it); }
inline void viswr(Assembler& a, Dest one, unsigned it, unsigned is) { second(a, 0x3F, one, is, it); }

// ---- integer registers, programs
inline void viadd(Assembler& a, unsigned id, unsigned is, unsigned it) { first(a, 0x30, none, id, is, it); }
inline void visub(Assembler& a, unsigned id, unsigned is, unsigned it) { first(a, 0x31, none, id, is, it); }
inline void viaddi(Assembler& a, unsigned it, unsigned is, int number) { first(a, 0x32, none, unsigned(number) & 31, is, it); }          // -16 to 15
inline void viand(Assembler& a, unsigned id, unsigned is, unsigned it) { first(a, 0x34, none, id, is, it); }
inline void vior(Assembler& a, unsigned id, unsigned is, unsigned it) { first(a, 0x35, none, id, is, it); }
inline void vcallms(Assembler& a, uint32_t address) { a.word(0x12u << 26 | 1u << 25 | (address >> 3 & 0x7FFF) << 6 | 0x38); }             // a byte address, a multiple of 8
inline void vcallmsr(Assembler& a) { a.word(0x12u << 26 | 1u << 25 | 27u << 11 | 0x39); }

}  // namespace vu0
}  // namespace nue::legacy::mips::test
