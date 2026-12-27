// The vector instructions whose VEX form is the legacy form done on one or two 128-bit halves. The SSE families describe each of theirs once; the AVX family
// writes every VEX form from the description, so the two never have to agree on names by hand.
//
// A lane helper works on the low 128 bits of its V256 arguments and never touches the upper half. Its signature is one of these shapes:
//
//   Binary        void h(V256& dst, const V256& src)                              dst = dst op src     addps, pand, pshufb
//   BinaryImm     template <uint8_t imm> void h(V256& dst, const V256& src)       dst = dst op src     shufps, pblendw, palignr, cmpps
//   Unary         void h(V256& dst, const V256& src)                              dst = op src         sqrtps, pabsb, movaps
//   UnaryImm      template <uint8_t imm> void h(V256& dst, const V256& src)       dst = op src         pshufd, roundps
//   ShiftImm      template <uint8_t imm> void h(V256& dst)                        dst = dst shifted    psrldq, pslld with an immediate
//   ScalarBinary  void h(V256& dst, const V256& src)                              low element only, rest of dst kept     addss, minsd
//   ScalarUnary   void h(V256& dst, const V256& src)                              low element only, rest of dst kept     sqrtss, cvtss2sd
//
// The immediate is a template argument because the processor's own instructions want a constant: the code written is x64_pshufd<0x1b>(c.v[0], c.v[1]).
// With `context` the helper takes X64Context& c first (it reads the rounding mode or writes flags).
// `dst` and `src` may be the same register: a helper reads all of its operands before it writes.
//
// The VEX form: `vop dst, a, b` is  t = a; h(t, b); dst = t  on each half the vector length covers, and bits above the length are cleared;
// a scalar VEX form takes the elements it does not compute from `a`. Both halves get the same immediate, except where it has bits for each element (shufpd, blendps,
// blendpd): there the upper half gets `imm >> upper_shift`.
//
// Not a lane instruction, and not registered here: one whose VEX.256 form is not the 128-bit one done twice (conversions that widen or narrow: cvtps2pd, cvtdq2pd,
// cvtpd2ps, cvtpd2dq, cvttpd2dq), one with an operand in a fixed register (blendvps), one that reads or writes a general register or the flags (pextrd, pinsrd, ptest,
// pmovmskb). Their VEX forms are written by hand in emit_avx_moves.cpp, with the same helpers where they fit.
#pragma once
#include <Zydis/Zydis.h>

#include <initializer_list>

namespace nue::x64recomp {

enum class LaneShape : unsigned char { Binary, BinaryImm, Unary, UnaryImm, ShiftImm, ScalarBinary, ScalarUnary };

struct LaneOp {
    ZydisMnemonic legacy = ZYDIS_MNEMONIC_INVALID;
    ZydisMnemonic vex = ZYDIS_MNEMONIC_INVALID;
    const char* helper = "";             // "x64_addps"
    LaneShape shape = LaneShape::Binary;
    bool context = false;
    unsigned memory_bytes = 16;          // how much of a memory source is read: 16, or 4 and 8 for scalar forms and movddup (whose VEX.256 form reads 32)
    unsigned upper_shift = 0;            // VEX.256: how far the immediate is shifted for the upper half
};

// pslld and its kin are two instructions under one mnemonic: Binary, by the count in a register or in memory, and ShiftImm. Both are added; `by_immediate` says which is
// wanted.
void add_lane_op(const LaneOp& op);                                                     // recomp/lane_ops.cpp
const LaneOp* lane_op_of_vex(ZydisMnemonic vex, bool by_immediate = false);             // null: not a lane instruction
const LaneOp* lane_op_of_legacy(ZydisMnemonic legacy, bool by_immediate = false);

class Emit;
class Registry;
// recomp/emit_lanes.cpp. Writes the legacy form of a lane instruction from its description, for every shape. False: not one of them, or its MMX form.
bool emit_lane_op(Emit& e);
// Adds each description and registers emit_lane_op for its legacy mnemonic: all that a family does for an instruction besides its helper and its test cases.
void register_lane_ops(Registry& r, std::initializer_list<LaneOp> ops);

}  // namespace nue::x64recomp
