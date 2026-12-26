// The vector instructions whose VEX form is the legacy form done on one or two 128-bit halves. The SSE families describe each of theirs once; the AVX family
// writes every VEX form from the description, so the two never have to agree on names by hand.
//
// A lane helper works on the low 128 bits of its V256 arguments and never touches the upper half. Its signature is one of these shapes:
//
//   Binary        void h(V256& dst, const V256& src)                 dst = dst op src                addps, pand, pshufb
//   BinaryImm     void h(V256& dst, const V256& src, uint8_t imm)    dst = dst op src                shufps, pblendw, palignr, cmpps
//   Unary         void h(V256& dst, const V256& src)                 dst = op src                    sqrtps, pabsb, movaps
//   UnaryImm      void h(V256& dst, const V256& src, uint8_t imm)    dst = op src                    pshufd, roundps
//   ShiftImm      void h(V256& dst, uint8_t imm)                     dst = dst shifted               psrldq, pslld with an immediate
//   ScalarBinary  void h(V256& dst, const V256& src)                 low element only, rest of dst kept     addss, minsd
//   ScalarUnary   void h(V256& dst, const V256& src)                 low element only, rest of dst kept     sqrtss, cvtss2sd
//
// With `context` the helper takes X64Context& c first (it reads the rounding mode or writes flags).
// The VEX form: `vop dst, a, b` is  t = a; h(t, b); dst = t  on each half the vector length covers, and bits above the length are cleared;
// a scalar VEX form takes the elements it does not compute from `a`.
#pragma once
#include <Zydis/Zydis.h>

namespace nue::x64recomp {

enum class LaneShape : unsigned char { Binary, BinaryImm, Unary, UnaryImm, ShiftImm, ScalarBinary, ScalarUnary };

struct LaneOp {
    ZydisMnemonic legacy = ZYDIS_MNEMONIC_INVALID;
    ZydisMnemonic vex = ZYDIS_MNEMONIC_INVALID;
    const char* helper = "";             // "x64_addps"
    LaneShape shape = LaneShape::Binary;
    bool context = false;
    unsigned memory_bytes = 16;          // how much of a memory source is read: 16, or 4 and 8 for scalar forms
};

void add_lane_op(const LaneOp& op);                      // recomp/lane_ops.cpp
const LaneOp* lane_op_of_vex(ZydisMnemonic vex);         // null: not a lane instruction
const LaneOp* lane_op_of_legacy(ZydisMnemonic legacy);

}  // namespace nue::x64recomp
