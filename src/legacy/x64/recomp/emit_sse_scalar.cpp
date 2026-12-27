// nue_x64_recomp, family "sse_scalar": arithmetic on one float or double, its compares, roundings and conversions, and the moves of vector registers (movaps
// movss movd movq movhps movmskps and the rest). Helpers: include/nue_legacy/x64/x64_sse_scalar.h. What is covered and where it differs from the processor:
// notes/sse_scalar.md.
//
// Most of them are lane instructions (lane_ops.h): a line in the table below, and emit_lanes.cpp writes them. A move to memory is not, so it has a function
// here, which the registry tries after that one. MMX registers answer false: movd and movq are the MMX family's too. So do the string instructions movsd and
// cmpsd, which have no vector operand.
#include "families.h"
#include "lane_ops.h"

namespace nue::x64recomp {
namespace {

bool is_xmm(const Emit& e, unsigned i) { return e.is_register(i) && ZydisRegisterGetClass(e.operand(i).reg.value) == ZYDIS_REGCLASS_XMM; }
bool is_general(const Emit& e, unsigned i) {
    if (!e.is_register(i)) return false;
    const ZydisRegisterClass k = ZydisRegisterGetClass(e.operand(i).reg.value);
    return k == ZYDIS_REGCLASS_GPR32 || k == ZYDIS_REGCLASS_GPR64;
}

// ---- moves

// The whole register, or its low 4 or 8 bytes: as many as the memory operand has. Alignment is not checked, and the hint of movntps and its kin is not taken.
bool emit_store(Emit& e) {
    if (!e.is_memory(0) || !is_xmm(e, 1)) return false;
    e.line("x64_vstore(%s, c.v[%u], %u);", e.address(0).c_str(), e.vector_index(1), e.bits(0) / 8);
    return true;
}
bool emit_store_high(Emit& e) {                        // movhps, movhpd
    if (!e.is_memory(0) || !is_xmm(e, 1)) return false;
    e.line("x64_store_high(%s, c.v[%u]);", e.address(0).c_str(), e.vector_index(1));
    return true;
}
bool emit_load_low(Emit& e) {                          // movss movsd movd movq from memory: the rest of the 16 bytes becomes 0, as in the temporary
    if (!is_xmm(e, 0) || !e.is_memory(1)) return false;
    e.line("{");
    const std::string source = e.vector(1, e.bits(1) / 8);
    e.line("x64_movaps(c.v[%u], %s); }", e.vector_index(0), source.c_str());
    return true;
}
bool emit_low(Emit& e) {                               // movss movsd movq between vector registers
    if (!is_xmm(e, 0) || !is_xmm(e, 1)) return false;
    const char* helper = e.in.is(ZYDIS_MNEMONIC_MOVSS) ? "x64_movss" : e.in.is(ZYDIS_MNEMONIC_MOVSD) ? "x64_movsd" : "x64_movq";
    e.line("%s(c.v[%u], c.v[%u]);", helper, e.vector_index(0), e.vector_index(1));
    return true;
}
bool emit_general(Emit& e) {                           // movd movq between a vector and a general register
    if (is_xmm(e, 0) && is_general(e, 1)) {
        e.line("%s(c.v[%u], %s);", e.bits(1) == 64 ? "x64_set_qword" : "x64_set_dword", e.vector_index(0), e.read(1).c_str());
        return true;
    }
    if (is_general(e, 0) && is_xmm(e, 1)) {
        e.write(0, e.format("%s(c.v[%u])", e.bits(0) == 64 ? "x64_low_qword" : "x64_low_dword", e.vector_index(1)));
        return true;
    }
    return false;
}
bool signs(Emit& e, const char* helper) {
    if (!is_xmm(e, 1)) return false;
    e.write(0, e.format("%s(c.v[%u])", helper, e.vector_index(1)));
    return true;
}
bool emit_movmskps(Emit& e) { return signs(e, "x64_movmskps"); }
bool emit_movmskpd(Emit& e) { return signs(e, "x64_movmskpd"); }

// ---- between vector registers and general registers or flags

bool compare(Emit& e, const char* helper) {
    e.line("{");
    const std::string source = e.vector(1, e.bits(1) / 8);
    e.line("%s(c, c.v[%u], %s, 0x%x); }", helper, e.vector_index(0), source.c_str(), e.live());
    return true;
}
bool emit_comiss(Emit& e) { return compare(e, "x64_comiss"); }
bool emit_comisd(Emit& e) { return compare(e, "x64_comisd"); }

bool from_integer(Emit& e, const char* helper) {
    const char* type = Emit::type(e.bits(1), true);
    e.line("%s<%s>(c.v[%u], %s(%s));", helper, type, e.vector_index(0), type, e.read(1).c_str());
    return true;
}
bool emit_cvtsi2ss(Emit& e) { return from_integer(e, "x64_cvtsi2ss"); }
bool emit_cvtsi2sd(Emit& e) { return from_integer(e, "x64_cvtsi2sd"); }

bool to_integer(Emit& e, const char* helper) {
    e.line("{");
    const std::string source = e.vector(1, e.bits(1) / 8);
    e.write(0, e.format("%s<%s>(%s)", helper, Emit::type(e.bits(0)), source.c_str()));
    e.line("}");
    return true;
}
bool emit_cvtss2si(Emit& e) { return to_integer(e, "x64_cvtss2si"); }
bool emit_cvttss2si(Emit& e) { return to_integer(e, "x64_cvttss2si"); }
bool emit_cvtsd2si(Emit& e) { return to_integer(e, "x64_cvtsd2si"); }
bool emit_cvttsd2si(Emit& e) { return to_integer(e, "x64_cvttsd2si"); }

}  // namespace

void register_sse_scalar(Registry& r) {
#define NUE_LANE(name, helper, shape, bytes) {ZYDIS_MNEMONIC_##name, ZYDIS_MNEMONIC_V##name, helper, LaneShape::shape, false, bytes}
    register_lane_ops(r, {
        NUE_LANE(ADDSS, "x64_addss", ScalarBinary, 4), NUE_LANE(ADDSD, "x64_addsd", ScalarBinary, 8),
        NUE_LANE(SUBSS, "x64_subss", ScalarBinary, 4), NUE_LANE(SUBSD, "x64_subsd", ScalarBinary, 8),
        NUE_LANE(MULSS, "x64_mulss", ScalarBinary, 4), NUE_LANE(MULSD, "x64_mulsd", ScalarBinary, 8),
        NUE_LANE(DIVSS, "x64_divss", ScalarBinary, 4), NUE_LANE(DIVSD, "x64_divsd", ScalarBinary, 8),
        NUE_LANE(MINSS, "x64_minss", ScalarBinary, 4), NUE_LANE(MINSD, "x64_minsd", ScalarBinary, 8),
        NUE_LANE(MAXSS, "x64_maxss", ScalarBinary, 4), NUE_LANE(MAXSD, "x64_maxsd", ScalarBinary, 8),
        NUE_LANE(SQRTSS, "x64_sqrtss", ScalarUnary, 4), NUE_LANE(SQRTSD, "x64_sqrtsd", ScalarUnary, 8),
        NUE_LANE(RCPSS, "x64_rcpss", ScalarUnary, 4), NUE_LANE(RSQRTSS, "x64_rsqrtss", ScalarUnary, 4),
        NUE_LANE(CVTSS2SD, "x64_cvtss2sd", ScalarUnary, 4), NUE_LANE(CVTSD2SS, "x64_cvtsd2ss", ScalarUnary, 8),
        NUE_LANE(ROUNDSS, "x64_roundss", BinaryImm, 4), NUE_LANE(ROUNDSD, "x64_roundsd", BinaryImm, 8),
        // 16 bytes from a register or from memory; to memory: below.
        NUE_LANE(MOVAPS, "x64_movaps", Unary, 16), NUE_LANE(MOVUPS, "x64_movaps", Unary, 16),
        NUE_LANE(MOVAPD, "x64_movaps", Unary, 16), NUE_LANE(MOVUPD, "x64_movaps", Unary, 16),
        NUE_LANE(MOVDQA, "x64_movaps", Unary, 16), NUE_LANE(MOVDQU, "x64_movaps", Unary, 16),
        NUE_LANE(LDDQU, "x64_movaps", Unary, 16), NUE_LANE(MOVNTDQA, "x64_movaps", Unary, 16),
        // One half of the 16 bytes, the other stays: from memory, or between registers.
        NUE_LANE(MOVLPS, "x64_movsd", Binary, 8), NUE_LANE(MOVLPD, "x64_movsd", Binary, 8),
        NUE_LANE(MOVHPS, "x64_movlhps", Binary, 8), NUE_LANE(MOVHPD, "x64_movlhps", Binary, 8),
        NUE_LANE(MOVLHPS, "x64_movlhps", Binary, 16), NUE_LANE(MOVHLPS, "x64_movhlps", Binary, 16),
        // A legacy compare has eight predicates and ignores the other bits, a VEX one has 32: two helpers.
        {ZYDIS_MNEMONIC_CMPSS, ZYDIS_MNEMONIC_INVALID, "x64_cmpss", LaneShape::BinaryImm, false, 4},
        {ZYDIS_MNEMONIC_CMPSD, ZYDIS_MNEMONIC_INVALID, "x64_cmpsd", LaneShape::BinaryImm, false, 8},
    });
#undef NUE_LANE
    add_lane_op({ZYDIS_MNEMONIC_INVALID, ZYDIS_MNEMONIC_VCMPSS, "x64_vcmpss", LaneShape::BinaryImm, false, 4});
    add_lane_op({ZYDIS_MNEMONIC_INVALID, ZYDIS_MNEMONIC_VCMPSD, "x64_vcmpsd", LaneShape::BinaryImm, false, 8});

    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVAPS, ZYDIS_MNEMONIC_MOVUPS, ZYDIS_MNEMONIC_MOVAPD, ZYDIS_MNEMONIC_MOVUPD, ZYDIS_MNEMONIC_MOVDQA,
                                  ZYDIS_MNEMONIC_MOVDQU, ZYDIS_MNEMONIC_MOVNTPS, ZYDIS_MNEMONIC_MOVNTPD, ZYDIS_MNEMONIC_MOVNTDQ, ZYDIS_MNEMONIC_MOVLPS,
                                  ZYDIS_MNEMONIC_MOVLPD, ZYDIS_MNEMONIC_MOVSS, ZYDIS_MNEMONIC_MOVSD, ZYDIS_MNEMONIC_MOVD, ZYDIS_MNEMONIC_MOVQ})
        r.add(m, &emit_store);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVHPS, ZYDIS_MNEMONIC_MOVHPD}) r.add(m, &emit_store_high);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVSS, ZYDIS_MNEMONIC_MOVSD, ZYDIS_MNEMONIC_MOVD, ZYDIS_MNEMONIC_MOVQ}) r.add(m, &emit_load_low);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVSS, ZYDIS_MNEMONIC_MOVSD, ZYDIS_MNEMONIC_MOVQ}) r.add(m, &emit_low);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVD, ZYDIS_MNEMONIC_MOVQ}) r.add(m, &emit_general);
    r.add(ZYDIS_MNEMONIC_MOVMSKPS, &emit_movmskps);
    r.add(ZYDIS_MNEMONIC_MOVMSKPD, &emit_movmskpd);

    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_COMISS, ZYDIS_MNEMONIC_UCOMISS}) r.add(m, &emit_comiss);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_COMISD, ZYDIS_MNEMONIC_UCOMISD}) r.add(m, &emit_comisd);
    r.add(ZYDIS_MNEMONIC_CVTSI2SS, &emit_cvtsi2ss);
    r.add(ZYDIS_MNEMONIC_CVTSI2SD, &emit_cvtsi2sd);
    r.add(ZYDIS_MNEMONIC_CVTSS2SI, &emit_cvtss2si);
    r.add(ZYDIS_MNEMONIC_CVTTSS2SI, &emit_cvttss2si);
    r.add(ZYDIS_MNEMONIC_CVTSD2SI, &emit_cvtsd2si);
    r.add(ZYDIS_MNEMONIC_CVTTSD2SI, &emit_cvttsd2si);
}

}  // namespace nue::x64recomp
