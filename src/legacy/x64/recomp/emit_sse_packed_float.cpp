// Packed float and double instructions, SSE to SSE4.1 (emit_sse_packed.cpp). Helpers: include/nue_legacy/x64/x64_sse_packed_float.h. What is covered, where it
// differs from the processor, and what the VEX forms need: notes/sse_packed_float.md.
//
// Nearly all of them are lane instructions (lane_ops.h): a line in the table below, and emit_lanes.cpp writes them. Three have a function here: blendvps (and
// blendvpd), whose mask is xmm0; insertps, which reads its immediate in another way when the source is in memory; extractps, which writes a general register or
// memory.
#include "packed.h"

namespace nue::x64recomp {
namespace {

bool emit_blendv(Emit& e) {
    e.line("{");
    const std::string source = e.vector(1, 16);
    e.line("%s(c.v[%u], %s, c.v[0]); }", e.in.is(ZYDIS_MNEMONIC_BLENDVPS) ? "x64_blendvps" : "x64_blendvpd", e.vector_index(0), source.c_str());
    return true;
}

bool emit_insertps(Emit& e) {
    // In memory there is one float: bits 6 and 7, which choose one of the four of a register, mean nothing.
    const unsigned immediate = unsigned(e.operand(2).imm.value.u) & (e.is_memory(1) ? 0x3Fu : 0xFFu);
    e.line("{");
    const std::string source = e.vector(1, 4);
    e.line("x64_insertps<0x%x>(c.v[%u], %s); }", immediate, e.vector_index(0), source.c_str());
    return true;
}

bool emit_extractps(Emit& e) {                         // to a general register of 64 bits too: the rest becomes 0
    e.write(0, e.format("x64_extractps<%u>(c.v[%u])", unsigned(e.operand(2).imm.value.u) & 3, e.vector_index(1)));
    return true;
}

}  // namespace

void register_sse_packed_float(Registry& r) {
#define NUE_LANE(name, helper, shape) {ZYDIS_MNEMONIC_##name, ZYDIS_MNEMONIC_V##name, helper, LaneShape::shape}
    register_lane_ops(r, {
        NUE_LANE(ANDPS, "x64_andps", Binary), NUE_LANE(ANDPD, "x64_andps", Binary),
        NUE_LANE(ANDNPS, "x64_andnps", Binary), NUE_LANE(ANDNPD, "x64_andnps", Binary),
        NUE_LANE(ORPS, "x64_orps", Binary), NUE_LANE(ORPD, "x64_orps", Binary),
        NUE_LANE(XORPS, "x64_xorps", Binary), NUE_LANE(XORPD, "x64_xorps", Binary),

        NUE_LANE(ADDPS, "x64_addps", Binary), NUE_LANE(ADDPD, "x64_addpd", Binary),
        NUE_LANE(SUBPS, "x64_subps", Binary), NUE_LANE(SUBPD, "x64_subpd", Binary),
        NUE_LANE(MULPS, "x64_mulps", Binary), NUE_LANE(MULPD, "x64_mulpd", Binary),
        NUE_LANE(DIVPS, "x64_divps", Binary), NUE_LANE(DIVPD, "x64_divpd", Binary),
        NUE_LANE(MINPS, "x64_minps", Binary), NUE_LANE(MINPD, "x64_minpd", Binary),
        NUE_LANE(MAXPS, "x64_maxps", Binary), NUE_LANE(MAXPD, "x64_maxpd", Binary),
        NUE_LANE(SQRTPS, "x64_sqrtps", Unary), NUE_LANE(SQRTPD, "x64_sqrtpd", Unary),
        NUE_LANE(RCPPS, "x64_rcpps", Unary), NUE_LANE(RSQRTPS, "x64_rsqrtps", Unary),
        NUE_LANE(HADDPS, "x64_haddps", Binary), NUE_LANE(HADDPD, "x64_haddpd", Binary),
        NUE_LANE(HSUBPS, "x64_hsubps", Binary), NUE_LANE(HSUBPD, "x64_hsubpd", Binary),
        NUE_LANE(ADDSUBPS, "x64_addsubps", Binary), NUE_LANE(ADDSUBPD, "x64_addsubpd", Binary),
        NUE_LANE(DPPS, "x64_dpps", BinaryImm), NUE_LANE(DPPD, "x64_dppd", BinaryImm),
        NUE_LANE(ROUNDPS, "x64_roundps", UnaryImm), NUE_LANE(ROUNDPD, "x64_roundpd", UnaryImm),

        NUE_LANE(SHUFPS, "x64_shufps", BinaryImm),
        NUE_LANE(UNPCKLPS, "x64_unpcklps", Binary), NUE_LANE(UNPCKHPS, "x64_unpckhps", Binary),
        NUE_LANE(UNPCKLPD, "x64_unpcklpd", Binary), NUE_LANE(UNPCKHPD, "x64_unpckhpd", Binary),
        NUE_LANE(MOVSHDUP, "x64_movshdup", Unary), NUE_LANE(MOVSLDUP, "x64_movsldup", Unary),
        {ZYDIS_MNEMONIC_MOVDDUP, ZYDIS_MNEMONIC_VMOVDDUP, "x64_movddup", LaneShape::Unary, false, 8},
        // A bit of the immediate, or two, for each element: the upper half of a VEX.256 form has its own.
        {ZYDIS_MNEMONIC_SHUFPD, ZYDIS_MNEMONIC_VSHUFPD, "x64_shufpd", LaneShape::BinaryImm, false, 16, 2},
        {ZYDIS_MNEMONIC_BLENDPS, ZYDIS_MNEMONIC_VBLENDPS, "x64_blendps", LaneShape::BinaryImm, false, 16, 4},
        {ZYDIS_MNEMONIC_BLENDPD, ZYDIS_MNEMONIC_VBLENDPD, "x64_blendpd", LaneShape::BinaryImm, false, 16, 2},

        NUE_LANE(CVTDQ2PS, "x64_cvtdq2ps", Unary), NUE_LANE(CVTPS2DQ, "x64_cvtps2dq", Unary), NUE_LANE(CVTTPS2DQ, "x64_cvttps2dq", Unary),
        // Lane instructions in their legacy form only: a VEX.256 one makes four elements of four, not two of two twice. The AVX family writes those by hand,
        // with the same helpers.
        {ZYDIS_MNEMONIC_CVTDQ2PD, ZYDIS_MNEMONIC_INVALID, "x64_cvtdq2pd", LaneShape::Unary, false, 8},
        {ZYDIS_MNEMONIC_CVTPS2PD, ZYDIS_MNEMONIC_INVALID, "x64_cvtps2pd", LaneShape::Unary, false, 8},
        {ZYDIS_MNEMONIC_CVTPD2DQ, ZYDIS_MNEMONIC_INVALID, "x64_cvtpd2dq", LaneShape::Unary},
        {ZYDIS_MNEMONIC_CVTTPD2DQ, ZYDIS_MNEMONIC_INVALID, "x64_cvttpd2dq", LaneShape::Unary},
        {ZYDIS_MNEMONIC_CVTPD2PS, ZYDIS_MNEMONIC_INVALID, "x64_cvtpd2ps", LaneShape::Unary},
        // A legacy compare has eight predicates and ignores the other bits, a VEX one has 32: two helpers.
        {ZYDIS_MNEMONIC_CMPPS, ZYDIS_MNEMONIC_INVALID, "x64_cmpps", LaneShape::BinaryImm},
        {ZYDIS_MNEMONIC_CMPPD, ZYDIS_MNEMONIC_INVALID, "x64_cmppd", LaneShape::BinaryImm},
    });
#undef NUE_LANE
    add_lane_op({ZYDIS_MNEMONIC_INVALID, ZYDIS_MNEMONIC_VCMPPS, "x64_vcmpps", LaneShape::BinaryImm});
    add_lane_op({ZYDIS_MNEMONIC_INVALID, ZYDIS_MNEMONIC_VCMPPD, "x64_vcmppd", LaneShape::BinaryImm});

    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_BLENDVPS, ZYDIS_MNEMONIC_BLENDVPD}) r.add(m, &emit_blendv);
    r.add(ZYDIS_MNEMONIC_INSERTPS, &emit_insertps);
    r.add(ZYDIS_MNEMONIC_EXTRACTPS, &emit_extractps);
}

}  // namespace nue::x64recomp
