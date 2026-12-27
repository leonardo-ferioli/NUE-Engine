// Packed integer instructions, SSE2 to SSE4.2 (emit_sse_packed.cpp). Helpers: include/nue_legacy/x64/x64_sse_packed_integer.h. What is covered, where it differs
// from the processor, and what the VEX forms need: notes/sse_packed_integer.md.
//
// Nearly all of them are lane instructions (lane_ops.h): a line in the table below, and emit_lanes.cpp writes them. Those that touch a general register, the
// flags, or an operand the instruction does not name have a function here: pextrb and its kin, pinsrb and its kin, pmovmskb, ptest, pblendvb, maskmovdqu.
// The forms with MMX registers answer false: they are the MMX family's (emit_mmx.cpp).
#include "packed.h"

namespace nue::x64recomp {
namespace {

bool is_xmm(const Emit& e, unsigned i) { return e.is_register(i) && ZydisRegisterGetClass(e.operand(i).reg.value) == ZYDIS_REGCLASS_XMM; }

// An immediate that names one of `elements`: the instruction ignores the bits above.
unsigned element(const Emit& e, unsigned elements) { return unsigned(e.operand(2).imm.value.u) & (elements - 1); }

// To a general register, whose other bits become 0, or to as many bytes of memory as the element has.
bool extract(Emit& e, const char* helper, unsigned elements) {
    if (!is_xmm(e, 1)) return false;
    e.write(0, e.format("%s<%u>(c.v[%u])", helper, element(e, elements), e.vector_index(1)));
    return true;
}
bool emit_pextrb(Emit& e) { return extract(e, "x64_pextrb", 16); }
bool emit_pextrw(Emit& e) { return extract(e, "x64_pextrw", 8); }
bool emit_pextrd(Emit& e) { return extract(e, "x64_pextrd", 4); }
bool emit_pextrq(Emit& e) { return extract(e, "x64_pextrq", 2); }

bool insert(Emit& e, const char* helper, unsigned elements) {
    if (!is_xmm(e, 0)) return false;
    e.line("%s<%u>(c.v[%u], %s);", helper, element(e, elements), e.vector_index(0), e.read(1).c_str());
    return true;
}
bool emit_pinsrb(Emit& e) { return insert(e, "x64_pinsrb", 16); }
bool emit_pinsrw(Emit& e) { return insert(e, "x64_pinsrw", 8); }
bool emit_pinsrd(Emit& e) { return insert(e, "x64_pinsrd", 4); }
bool emit_pinsrq(Emit& e) { return insert(e, "x64_pinsrq", 2); }

bool emit_pmovmskb(Emit& e) {
    if (!is_xmm(e, 1)) return false;
    e.write(0, e.format("x64_pmovmskb(c.v[%u])", e.vector_index(1)));
    return true;
}

bool emit_ptest(Emit& e) {
    e.line("{");
    const std::string source = e.vector(1, 16);
    e.line("x64_ptest(c, c.v[%u], %s, 0x%x); }", e.vector_index(0), source.c_str(), e.live());
    return true;
}

bool emit_pblendvb(Emit& e) {                          // the mask is xmm0
    e.line("{");
    const std::string source = e.vector(1, 16);
    e.line("x64_pblendvb(c.v[%u], %s, c.v[0]); }", e.vector_index(0), source.c_str());
    return true;
}

bool emit_maskmovdqu(Emit& e) {                        // operand 2 is a hidden one: the memory at rdi, with the segment and the address size of the prefixes
    e.line("x64_maskmovdqu(%s, c.v[%u], c.v[%u]);", e.address(2).c_str(), e.vector_index(0), e.vector_index(1));
    return true;
}

}  // namespace

void register_sse_packed_integer(Registry& r) {
#define NUE_LANE(name, helper, shape) {ZYDIS_MNEMONIC_##name, ZYDIS_MNEMONIC_V##name, helper, LaneShape::shape}
#define NUE_SHIFT(name, helper) NUE_LANE(name, helper, Binary), NUE_LANE(name, helper "_imm", ShiftImm)
#define NUE_WIDEN(name, helper, bytes) {ZYDIS_MNEMONIC_##name, ZYDIS_MNEMONIC_V##name, helper, LaneShape::Unary, false, bytes}
    register_lane_ops(r, {
        NUE_LANE(PAND, "x64_pand", Binary), NUE_LANE(PANDN, "x64_pandn", Binary), NUE_LANE(POR, "x64_por", Binary), NUE_LANE(PXOR, "x64_pxor", Binary),

        NUE_LANE(PADDB, "x64_paddb", Binary), NUE_LANE(PADDW, "x64_paddw", Binary), NUE_LANE(PADDD, "x64_paddd", Binary), NUE_LANE(PADDQ, "x64_paddq", Binary),
        NUE_LANE(PSUBB, "x64_psubb", Binary), NUE_LANE(PSUBW, "x64_psubw", Binary), NUE_LANE(PSUBD, "x64_psubd", Binary), NUE_LANE(PSUBQ, "x64_psubq", Binary),
        NUE_LANE(PADDSB, "x64_paddsb", Binary), NUE_LANE(PADDSW, "x64_paddsw", Binary),
        NUE_LANE(PADDUSB, "x64_paddusb", Binary), NUE_LANE(PADDUSW, "x64_paddusw", Binary),
        NUE_LANE(PSUBSB, "x64_psubsb", Binary), NUE_LANE(PSUBSW, "x64_psubsw", Binary),
        NUE_LANE(PSUBUSB, "x64_psubusb", Binary), NUE_LANE(PSUBUSW, "x64_psubusw", Binary),
        NUE_LANE(PHADDW, "x64_phaddw", Binary), NUE_LANE(PHADDD, "x64_phaddd", Binary), NUE_LANE(PHADDSW, "x64_phaddsw", Binary),
        NUE_LANE(PHSUBW, "x64_phsubw", Binary), NUE_LANE(PHSUBD, "x64_phsubd", Binary), NUE_LANE(PHSUBSW, "x64_phsubsw", Binary),
        NUE_LANE(PAVGB, "x64_pavgb", Binary), NUE_LANE(PAVGW, "x64_pavgw", Binary),
        NUE_LANE(PABSB, "x64_pabsb", Unary), NUE_LANE(PABSW, "x64_pabsw", Unary), NUE_LANE(PABSD, "x64_pabsd", Unary),
        NUE_LANE(PSIGNB, "x64_psignb", Binary), NUE_LANE(PSIGNW, "x64_psignw", Binary), NUE_LANE(PSIGND, "x64_psignd", Binary),
        NUE_LANE(PSADBW, "x64_psadbw", Binary),
        // Three bits of the immediate for each half of the VEX.256 form.
        {ZYDIS_MNEMONIC_MPSADBW, ZYDIS_MNEMONIC_VMPSADBW, "x64_mpsadbw", LaneShape::BinaryImm, false, 16, 3},

        NUE_LANE(PMULLW, "x64_pmullw", Binary), NUE_LANE(PMULLD, "x64_pmulld", Binary),
        NUE_LANE(PMULHW, "x64_pmulhw", Binary), NUE_LANE(PMULHUW, "x64_pmulhuw", Binary), NUE_LANE(PMULHRSW, "x64_pmulhrsw", Binary),
        NUE_LANE(PMULUDQ, "x64_pmuludq", Binary), NUE_LANE(PMULDQ, "x64_pmuldq", Binary),
        NUE_LANE(PMADDWD, "x64_pmaddwd", Binary), NUE_LANE(PMADDUBSW, "x64_pmaddubsw", Binary),

        NUE_LANE(PCMPEQB, "x64_pcmpeqb", Binary), NUE_LANE(PCMPEQW, "x64_pcmpeqw", Binary),
        NUE_LANE(PCMPEQD, "x64_pcmpeqd", Binary), NUE_LANE(PCMPEQQ, "x64_pcmpeqq", Binary),
        NUE_LANE(PCMPGTB, "x64_pcmpgtb", Binary), NUE_LANE(PCMPGTW, "x64_pcmpgtw", Binary),
        NUE_LANE(PCMPGTD, "x64_pcmpgtd", Binary), NUE_LANE(PCMPGTQ, "x64_pcmpgtq", Binary),
        NUE_LANE(PMINSB, "x64_pminsb", Binary), NUE_LANE(PMINSW, "x64_pminsw", Binary), NUE_LANE(PMINSD, "x64_pminsd", Binary),
        NUE_LANE(PMINUB, "x64_pminub", Binary), NUE_LANE(PMINUW, "x64_pminuw", Binary), NUE_LANE(PMINUD, "x64_pminud", Binary),
        NUE_LANE(PMAXSB, "x64_pmaxsb", Binary), NUE_LANE(PMAXSW, "x64_pmaxsw", Binary), NUE_LANE(PMAXSD, "x64_pmaxsd", Binary),
        NUE_LANE(PMAXUB, "x64_pmaxub", Binary), NUE_LANE(PMAXUW, "x64_pmaxuw", Binary), NUE_LANE(PMAXUD, "x64_pmaxud", Binary),
        NUE_LANE(PHMINPOSUW, "x64_phminposuw", Unary),

        NUE_SHIFT(PSLLW, "x64_psllw"), NUE_SHIFT(PSLLD, "x64_pslld"), NUE_SHIFT(PSLLQ, "x64_psllq"),
        NUE_SHIFT(PSRLW, "x64_psrlw"), NUE_SHIFT(PSRLD, "x64_psrld"), NUE_SHIFT(PSRLQ, "x64_psrlq"),
        NUE_SHIFT(PSRAW, "x64_psraw"), NUE_SHIFT(PSRAD, "x64_psrad"),
        NUE_LANE(PSLLDQ, "x64_pslldq", ShiftImm), NUE_LANE(PSRLDQ, "x64_psrldq", ShiftImm),

        NUE_LANE(PSHUFB, "x64_pshufb", Binary), NUE_LANE(PSHUFD, "x64_pshufd", UnaryImm),
        NUE_LANE(PSHUFLW, "x64_pshuflw", UnaryImm), NUE_LANE(PSHUFHW, "x64_pshufhw", UnaryImm),
        NUE_LANE(PALIGNR, "x64_palignr", BinaryImm), NUE_LANE(PBLENDW, "x64_pblendw", BinaryImm),
        NUE_LANE(PUNPCKLBW, "x64_punpcklbw", Binary), NUE_LANE(PUNPCKLWD, "x64_punpcklwd", Binary),
        NUE_LANE(PUNPCKLDQ, "x64_punpckldq", Binary), NUE_LANE(PUNPCKLQDQ, "x64_punpcklqdq", Binary),
        NUE_LANE(PUNPCKHBW, "x64_punpckhbw", Binary), NUE_LANE(PUNPCKHWD, "x64_punpckhwd", Binary),
        NUE_LANE(PUNPCKHDQ, "x64_punpckhdq", Binary), NUE_LANE(PUNPCKHQDQ, "x64_punpckhqdq", Binary),
        NUE_LANE(PACKSSWB, "x64_packsswb", Binary), NUE_LANE(PACKSSDW, "x64_packssdw", Binary),
        NUE_LANE(PACKUSWB, "x64_packuswb", Binary), NUE_LANE(PACKUSDW, "x64_packusdw", Binary),

        // They have a VEX mnemonic for the sake of its 128-bit form. That of 256 bits is not this one done twice, but it is AVX2, like all integers of that length.
        NUE_WIDEN(PMOVSXBW, "x64_pmovsxbw", 8), NUE_WIDEN(PMOVSXBD, "x64_pmovsxbd", 4), NUE_WIDEN(PMOVSXBQ, "x64_pmovsxbq", 2),
        NUE_WIDEN(PMOVSXWD, "x64_pmovsxwd", 8), NUE_WIDEN(PMOVSXWQ, "x64_pmovsxwq", 4), NUE_WIDEN(PMOVSXDQ, "x64_pmovsxdq", 8),
        NUE_WIDEN(PMOVZXBW, "x64_pmovzxbw", 8), NUE_WIDEN(PMOVZXBD, "x64_pmovzxbd", 4), NUE_WIDEN(PMOVZXBQ, "x64_pmovzxbq", 2),
        NUE_WIDEN(PMOVZXWD, "x64_pmovzxwd", 8), NUE_WIDEN(PMOVZXWQ, "x64_pmovzxwq", 4), NUE_WIDEN(PMOVZXDQ, "x64_pmovzxdq", 8),
    });
#undef NUE_LANE
#undef NUE_SHIFT
#undef NUE_WIDEN

    r.add(ZYDIS_MNEMONIC_PEXTRB, &emit_pextrb);
    r.add(ZYDIS_MNEMONIC_PEXTRW, &emit_pextrw);
    r.add(ZYDIS_MNEMONIC_PEXTRD, &emit_pextrd);
    r.add(ZYDIS_MNEMONIC_PEXTRQ, &emit_pextrq);
    r.add(ZYDIS_MNEMONIC_PINSRB, &emit_pinsrb);
    r.add(ZYDIS_MNEMONIC_PINSRW, &emit_pinsrw);
    r.add(ZYDIS_MNEMONIC_PINSRD, &emit_pinsrd);
    r.add(ZYDIS_MNEMONIC_PINSRQ, &emit_pinsrq);
    r.add(ZYDIS_MNEMONIC_PMOVMSKB, &emit_pmovmskb);
    r.add(ZYDIS_MNEMONIC_PTEST, &emit_ptest);
    r.add(ZYDIS_MNEMONIC_PBLENDVB, &emit_pblendvb);
    r.add(ZYDIS_MNEMONIC_MASKMOVDQU, &emit_maskmovdqu);
}

}  // namespace nue::x64recomp
