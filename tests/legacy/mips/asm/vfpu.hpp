// The PSP's vector unit for the Assembler of assembler.hpp. Each function appends one instruction; the size is the first operand (1 single, 2 pair, 3 triple, 4 quad), then the operands as assemblers write them.
//
//   using namespace nue::legacy::mips::test;
//   using namespace nue::legacy::mips::test::vfpu;
//   vadd(a, 3, C(1, 0, 0), C(2, 0, 0), R(3, 0, 1));         vadd.t C100, C200, R301
//   vmmul(a, 4, M(0), E(1), M(2));                          vmmul.q M000, M100, M200: the word holds the transposed first operand, and so does this call
//   vtfm(a, 4, C(0, 0, 0), E(1), C(2, 0, 0));               vtfm4.q C000, E100, C200
//   vpfxs(a, source(Y, minus(X), one, absolute(W)));        vpfxs [y, -x, 1, |w|]
//   lv_q(a, C(0, 1, 0), 16, a0);                            lv.q C010, 16(a0)
#pragma once

#include "mips/asm/assembler.hpp"

namespace nue::legacy::mips::test::vfpu {

// ---------------------------------------------------------------------------------------------------- registers: matrix, column, row, as in the name. S for one number, C a column, R a row, M a matrix, E a transposed one
constexpr unsigned S(unsigned matrix, unsigned column, unsigned row) { return column | matrix << 2 | row << 5; }
constexpr unsigned C(unsigned matrix, unsigned column, unsigned row = 0) { return column | matrix << 2 | (row ? 0x40 : 0); }                 // row 2 of a pair, 1 of a triple
constexpr unsigned R(unsigned matrix, unsigned column, unsigned row) { return row | matrix << 2 | 0x20 | (column ? 0x40 : 0); }
constexpr unsigned M(unsigned matrix, unsigned column = 0, unsigned row = 0) { return C(matrix, column, row); }
constexpr unsigned E(unsigned matrix, unsigned column = 0, unsigned row = 0) { return R(matrix, column, row); }

// ---------------------------------------------------------------------------------------------------- prefixes
struct Term { unsigned lane; bool absolute, constant, negative; };
inline constexpr Term X = {0, false, false, false}, Y = {1, false, false, false}, Z = {2, false, false, false}, W = {3, false, false, false};
inline constexpr Term nought = {0, false, true, false}, one = {1, false, true, false}, two = {2, false, true, false}, half = {3, false, true, false};
inline constexpr Term three = {0, true, true, false}, third = {1, true, true, false}, fourth = {2, true, true, false}, sixth = {3, true, true, false};
constexpr Term minus(Term t) { t.negative = true; return t; }
constexpr Term absolute(Term t) { t.absolute = true; return t; }
constexpr uint32_t source(Term x, Term y, Term z, Term w) {
    const Term terms[4] = {x, y, z, w};
    uint32_t word = 0;
    for (unsigned i = 0; i < 4; ++i) word |= terms[i].lane << 2 * i | unsigned(terms[i].absolute) << (8 + i) | unsigned(terms[i].constant) << (12 + i) | unsigned(terms[i].negative) << (16 + i);
    return word;
}
enum Write : unsigned { whole = 0, unit = 1, both_signs = 3, masked = 16 };                                  // unit: clamped to 0 .. 1, both_signs: to -1 .. 1, masked: not written
constexpr uint32_t destination(Write x, Write y, Write z, Write w) {
    const Write lanes[4] = {x, y, z, w};
    uint32_t word = 0;
    for (unsigned i = 0; i < 4; ++i) word |= lanes[i] == masked ? 1u << (8 + i) : unsigned(lanes[i]) << 2 * i;
    return word;
}
inline void vpfxs(Assembler& a, uint32_t v) { a.word(0x37u << 26 | v); }
inline void vpfxt(Assembler& a, uint32_t v) { a.word(0x37u << 26 | 2u << 23 | v); }
inline void vpfxd(Assembler& a, uint32_t v) { a.word(0x37u << 26 | 4u << 23 | v); }

// ---------------------------------------------------------------------------------------------------- the shapes of the words
constexpr uint32_t sized(unsigned n) { return ((n - 1) & 1) << 7 | ((n - 1) >> 1) << 15; }
inline void three_op(Assembler& a, unsigned op, unsigned which, unsigned n, unsigned vd, unsigned vs, unsigned vt) { a.word(op << 26 | which << 23 | vt << 16 | vs << 8 | vd | sized(n)); }
inline void unary_op(Assembler& a, unsigned upper, unsigned n, unsigned vd, unsigned vs) { a.word(0x34u << 26 | upper << 16 | vs << 8 | vd | sized(n)); }          // opcode 0x34: bits 16 to 25 choose

#define NUE_THREE(name, op, which) inline void name(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned vt) { three_op(a, op, which, n, vd, vs, vt); }
NUE_THREE(vadd, 0x18, 0) NUE_THREE(vsub, 0x18, 1) NUE_THREE(vsbn, 0x18, 2) NUE_THREE(vdiv, 0x18, 7)
NUE_THREE(vmul, 0x19, 0) NUE_THREE(vdot, 0x19, 1) NUE_THREE(vscl, 0x19, 2) NUE_THREE(vhdp, 0x19, 4) NUE_THREE(vcrs, 0x19, 5) NUE_THREE(vdet, 0x19, 6)
NUE_THREE(vmin, 0x1B, 2) NUE_THREE(vmax, 0x1B, 3) NUE_THREE(vscmp, 0x1B, 5) NUE_THREE(vsge, 0x1B, 6) NUE_THREE(vslt, 0x1B, 7)
NUE_THREE(vmmul, 0x3C, 0) NUE_THREE(vmscl, 0x3C, 4) NUE_THREE(vcrsp, 0x3C, 5) NUE_THREE(vqmul, 0x3C, 5)                          // vcrsp.t and vqmul.q: the size tells them apart
#undef NUE_THREE
inline void vtfm(Assembler& a, unsigned rows, unsigned vd, unsigned vs, unsigned vt) { three_op(a, 0x3C, rows - 1, rows, vd, vs, vt); }              // vtfm2.p, vtfm3.t, vtfm4.q
inline void vhtfm(Assembler& a, unsigned rows, unsigned vd, unsigned vs, unsigned vt) { three_op(a, 0x3C, rows - 1, rows - 1, vd, vs, vt); }        // vhtfm2.p, vhtfm3.t, vhtfm4.q

enum Condition : unsigned { FL, EQ, LT, LE, TR, NE, GE, GT, EZ, EN, EI, ES, NZ, NN, NI, NS };
inline void vcmp(Assembler& a, unsigned n, Condition c, unsigned vs, unsigned vt) { three_op(a, 0x1B, 0, n, c, vs, vt); }

#define NUE_TWO(name, group, which) inline void name(Assembler& a, unsigned n, unsigned vd, unsigned vs) { unary_op(a, (group) << 3 | (which), n, vd, vs); }
NUE_TWO(vmov, 0, 0) NUE_TWO(vabs, 0, 1) NUE_TWO(vneg, 0, 2) NUE_TWO(vsat0, 0, 4) NUE_TWO(vsat1, 0, 5)
NUE_TWO(vrcp, 2, 0) NUE_TWO(vrsq, 2, 1) NUE_TWO(vsin, 2, 2) NUE_TWO(vcos, 2, 3) NUE_TWO(vexp2, 2, 4) NUE_TWO(vlog2, 2, 5) NUE_TWO(vsqrt, 2, 6) NUE_TWO(vasin, 2, 7)
NUE_TWO(vnrcp, 3, 0) NUE_TWO(vnsin, 3, 2) NUE_TWO(vrexp2, 3, 4)
NUE_TWO(vf2h, 6, 2) NUE_TWO(vh2f, 6, 3) NUE_TWO(vsbz, 6, 6) NUE_TWO(vlgb, 6, 7)
NUE_TWO(vuc2ifs, 7, 0) NUE_TWO(vc2i, 7, 1) NUE_TWO(vus2i, 7, 2) NUE_TWO(vs2i, 7, 3) NUE_TWO(vi2uc, 7, 4) NUE_TWO(vi2c, 7, 5) NUE_TWO(vi2us, 7, 6) NUE_TWO(vi2s, 7, 7)
NUE_TWO(vsrt1, 8, 0) NUE_TWO(vsrt2, 8, 1) NUE_TWO(vbfy1, 8, 2) NUE_TWO(vbfy2, 8, 3) NUE_TWO(vocp, 8, 4) NUE_TWO(vsocp, 8, 5) NUE_TWO(vfad, 8, 6) NUE_TWO(vavg, 8, 7)
NUE_TWO(vsrt3, 9, 0) NUE_TWO(vsrt4, 9, 1) NUE_TWO(vsgn, 9, 2)
NUE_TWO(vt4444, 11, 1) NUE_TWO(vt5551, 11, 2) NUE_TWO(vt5650, 11, 3)
#undef NUE_TWO
#define NUE_ONE(name, group, which) inline void name(Assembler& a, unsigned n, unsigned vd) { unary_op(a, (group) << 3 | (which), n, vd, 0); }
NUE_ONE(vidt, 0, 3) NUE_ONE(vzero, 0, 6) NUE_ONE(vone, 0, 7) NUE_ONE(vrndi, 4, 1) NUE_ONE(vrndf1, 4, 2) NUE_ONE(vrndf2, 4, 3)
#undef NUE_ONE
inline void vrnds(Assembler& a, unsigned vs) { unary_op(a, 4 << 3, 1, 0, vs); }
inline void vcst(Assembler& a, unsigned n, unsigned vd, unsigned which) { unary_op(a, 0x60 | which, n, vd, 0); }
// A conversion with a scale, 0 to 31
inline void vf2in(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned scale) { unary_op(a, 0x200 | 0 << 5 | scale, n, vd, vs); }
inline void vf2iz(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned scale) { unary_op(a, 0x200 | 1 << 5 | scale, n, vd, vs); }
inline void vf2iu(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned scale) { unary_op(a, 0x200 | 2 << 5 | scale, n, vd, vs); }
inline void vf2id(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned scale) { unary_op(a, 0x200 | 3 << 5 | scale, n, vd, vs); }
inline void vi2f(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned scale) { unary_op(a, 0x200 | 4 << 5 | scale, n, vd, vs); }
inline void vcmovt(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned condition) { unary_op(a, 0x200 | 5 << 5 | 0 << 3 | condition, n, vd, vs); }         // 0 to 5, or 6 for each lane its own
inline void vcmovf(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned condition) { unary_op(a, 0x200 | 5 << 5 | 1 << 3 | condition, n, vd, vs); }
inline void vwbn(Assembler& a, unsigned vd, unsigned vs, unsigned exponent) { unary_op(a, 0x300 | exponent, 1, vd, vs); }

// ---- matrices without a second operand, and vrot: `places` has the lane of the cosine in bits 0-1, of the sine in bits 2-3, bit 4 for -sine
inline void vmmov(Assembler& a, unsigned n, unsigned vd, unsigned vs) { three_op(a, 0x3C, 7, n, vd, vs, 0); }
inline void vmidt(Assembler& a, unsigned n, unsigned vd) { three_op(a, 0x3C, 7, n, vd, 0, 3); }
inline void vmzero(Assembler& a, unsigned n, unsigned vd) { three_op(a, 0x3C, 7, n, vd, 0, 6); }
inline void vmone(Assembler& a, unsigned n, unsigned vd) { three_op(a, 0x3C, 7, n, vd, 0, 7); }
inline void vrot(Assembler& a, unsigned n, unsigned vd, unsigned vs, unsigned places) { three_op(a, 0x3C, 7, n, vd, vs, 0x20 | places); }

inline void viim(Assembler& a, unsigned vt, int32_t whole) { a.word(0x37u << 26 | 6u << 23 | vt << 16 | (uint32_t(whole) & 0xFFFF)); }
inline void vfim(Assembler& a, unsigned vt, uint32_t half) { a.word(0x37u << 26 | 7u << 23 | vt << 16 | half); }

// ---------------------------------------------------------------------------------------------------- memory. A quad is a column or a row from its begin
inline void single(Assembler& a, unsigned op, unsigned vt, int32_t offset, Reg base) { a.word(op << 26 | unsigned(base) << 21 | (vt & 31) << 16 | (uint32_t(offset) & 0xFFFC) | vt >> 5); }
inline void quad(Assembler& a, unsigned op, unsigned vt, int32_t offset, Reg base, unsigned second) {
    a.word(op << 26 | unsigned(base) << 21 | (vt & 31) << 16 | (uint32_t(offset) & 0xFFFC) | second << 1 | (vt >> 5 & 1));
}
inline void lv_s(Assembler& a, unsigned vt, int32_t offset, Reg base) { single(a, 0x32, vt, offset, base); }
inline void sv_s(Assembler& a, unsigned vt, int32_t offset, Reg base) { single(a, 0x3A, vt, offset, base); }
inline void lv_q(Assembler& a, unsigned vt, int32_t offset, Reg base) { quad(a, 0x36, vt, offset, base, 0); }
inline void sv_q(Assembler& a, unsigned vt, int32_t offset, Reg base) { quad(a, 0x3E, vt, offset, base, 0); }
inline void sv_q_wb(Assembler& a, unsigned vt, int32_t offset, Reg base) { quad(a, 0x3E, vt, offset, base, 1); }
inline void lvl_q(Assembler& a, unsigned vt, int32_t offset, Reg base) { quad(a, 0x35, vt, offset, base, 0); }
inline void lvr_q(Assembler& a, unsigned vt, int32_t offset, Reg base) { quad(a, 0x35, vt, offset, base, 1); }
inline void svl_q(Assembler& a, unsigned vt, int32_t offset, Reg base) { quad(a, 0x3D, vt, offset, base, 0); }
inline void svr_q(Assembler& a, unsigned vt, int32_t offset, Reg base) { quad(a, 0x3D, vt, offset, base, 1); }

// ---------------------------------------------------------------------------------------------------- moves, branches, the rest. Control registers are 0 to 15 here, 128 more in the names of mfvc and mtvc
inline void mfv(Assembler& a, Reg rt, unsigned vd) { a.word(0x12u << 26 | 3u << 21 | unsigned(rt) << 16 | vd); }
inline void mtv(Assembler& a, Reg rt, unsigned vd) { a.word(0x12u << 26 | 7u << 21 | unsigned(rt) << 16 | vd); }
inline void mfvc(Assembler& a, Reg rt, unsigned control) { mfv(a, rt, 0x80 | control); }
inline void mtvc(Assembler& a, Reg rt, unsigned control) { mtv(a, rt, 0x80 | control); }
inline void vmfvc(Assembler& a, unsigned vd, unsigned control) { unary_op(a, 0x50, 3, vd, control); }                       // the size bits are part of what these two are
inline void vmtvc(Assembler& a, unsigned control, unsigned vs) { unary_op(a, 0x51, 2, control, vs); }
inline void bvf(Assembler& a, unsigned condition, Assembler::Label l) { a.branch(0x12, Reg(0x08), Reg(condition << 2 | 0), l); }
inline void bvt(Assembler& a, unsigned condition, Assembler::Label l) { a.branch(0x12, Reg(0x08), Reg(condition << 2 | 1), l); }
inline void bvfl(Assembler& a, unsigned condition, Assembler::Label l) { a.branch(0x12, Reg(0x08), Reg(condition << 2 | 2), l); }
inline void bvtl(Assembler& a, unsigned condition, Assembler::Label l) { a.branch(0x12, Reg(0x08), Reg(condition << 2 | 3), l); }
inline void vnop(Assembler& a) { a.word(0xFFFF0000); }
inline void vsync(Assembler& a) { a.word(0xFFFF0320); }
inline void vflush(Assembler& a) { a.word(0xFFFF040D); }
inline void vsync2(Assembler& a) { mfv(a, zero, 0xFF); }

}  // namespace nue::legacy::mips::test::vfpu
