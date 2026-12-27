// nue_x64_recomp, family "mmx": MMX, on the registers of the x87 unit, with what SSE, SSE2 and SSSE3 added to it. The code it writes calls the helpers of
// include/nue_legacy/x64/x64_mmx.h. What is covered and where it differs from the processor: notes/mmx.md.
//
// Most mnemonics are the SSE families' too. The registry asks those first, and they answer false for an MMX register; the functions here answer false when there is none.
// Nearly all instructions are a line in the table below: `mmN = way<helper>(mmN, source)`, where the helper is the one of the 128-bit instruction and the way says how
// 64 bits go through it. x64_set_mm also does what every MMX instruction does to the unit; one that only reads a register says so with x64_mm_state.
#include "families.h"

namespace nue::x64recomp {
namespace {

bool is_class(const Emit& e, unsigned i, ZydisRegisterClass k) { return i < e.count() && e.is_register(i) && ZydisRegisterGetClass(e.operand(i).reg.value) == k; }
bool is_mm(const Emit& e, unsigned i) { return is_class(e, i, ZYDIS_REGCLASS_MMX); }
bool is_xmm(const Emit& e, unsigned i) { return is_class(e, i, ZYDIS_REGCLASS_XMM); }
unsigned index_of(const Emit& e, unsigned i) { return e.operand(i).reg.value - ZYDIS_REGISTER_MM0; }
unsigned immediate_of(const Emit& e) { return unsigned(e.operand(e.count() - 1).imm.value.u & 0xFF); }

std::string mm(const Emit& e, unsigned i) { return e.format("x64_mm(c, %u)", index_of(e, i)); }
// An MMX register, or 64 bits from anywhere else; 32 bits (punpcklbw and its kin from memory, movd) come with zeros above. A load is ordered like one of a general
// register: movq is how 32-bit code reads 64 bits at once.
std::string source(const Emit& e, unsigned i) { return is_mm(e, i) ? mm(e, i) : e.read(i, 64); }

struct Operation { ZydisMnemonic mnemonic; const char* way; const char* helper; };
#define NUE_MM(name, way, helper) {ZYDIS_MNEMONIC_##name, "x64_mm_" way, "x64_" helper}
constexpr Operation kOperations[] = {
    NUE_MM(PAND, "each", "pand"), NUE_MM(PANDN, "each", "pandn"), NUE_MM(POR, "each", "por"), NUE_MM(PXOR, "each", "pxor"),

    NUE_MM(PADDB, "each", "paddb"), NUE_MM(PADDW, "each", "paddw"), NUE_MM(PADDD, "each", "paddd"), NUE_MM(PADDQ, "each", "paddq"),
    NUE_MM(PSUBB, "each", "psubb"), NUE_MM(PSUBW, "each", "psubw"), NUE_MM(PSUBD, "each", "psubd"), NUE_MM(PSUBQ, "each", "psubq"),
    NUE_MM(PADDSB, "each", "paddsb"), NUE_MM(PADDSW, "each", "paddsw"), NUE_MM(PADDUSB, "each", "paddusb"), NUE_MM(PADDUSW, "each", "paddusw"),
    NUE_MM(PSUBSB, "each", "psubsb"), NUE_MM(PSUBSW, "each", "psubsw"), NUE_MM(PSUBUSB, "each", "psubusb"), NUE_MM(PSUBUSW, "each", "psubusw"),
    NUE_MM(PHADDW, "joined", "phaddw"), NUE_MM(PHADDD, "joined", "phaddd"), NUE_MM(PHADDSW, "joined", "phaddsw"),
    NUE_MM(PHSUBW, "joined", "phsubw"), NUE_MM(PHSUBD, "joined", "phsubd"), NUE_MM(PHSUBSW, "joined", "phsubsw"),
    NUE_MM(PAVGB, "each", "pavgb"), NUE_MM(PAVGW, "each", "pavgw"), NUE_MM(PSADBW, "each", "psadbw"),
    NUE_MM(PABSB, "each", "pabsb"), NUE_MM(PABSW, "each", "pabsw"), NUE_MM(PABSD, "each", "pabsd"),            // the first argument means nothing to these three
    NUE_MM(PSIGNB, "each", "psignb"), NUE_MM(PSIGNW, "each", "psignw"), NUE_MM(PSIGND, "each", "psignd"),

    NUE_MM(PMULLW, "each", "pmullw"), NUE_MM(PMULHW, "each", "pmulhw"), NUE_MM(PMULHUW, "each", "pmulhuw"), NUE_MM(PMULHRSW, "each", "pmulhrsw"),
    NUE_MM(PMULUDQ, "each", "pmuludq"), NUE_MM(PMADDWD, "each", "pmaddwd"), NUE_MM(PMADDUBSW, "each", "pmaddubsw"),

    NUE_MM(PCMPEQB, "each", "pcmpeqb"), NUE_MM(PCMPEQW, "each", "pcmpeqw"), NUE_MM(PCMPEQD, "each", "pcmpeqd"),
    NUE_MM(PCMPGTB, "each", "pcmpgtb"), NUE_MM(PCMPGTW, "each", "pcmpgtw"), NUE_MM(PCMPGTD, "each", "pcmpgtd"),
    NUE_MM(PMINUB, "each", "pminub"), NUE_MM(PMINSW, "each", "pminsw"), NUE_MM(PMAXUB, "each", "pmaxub"), NUE_MM(PMAXSW, "each", "pmaxsw"),

    NUE_MM(PSLLW, "each", "psllw"), NUE_MM(PSLLD, "each", "pslld"), NUE_MM(PSLLQ, "each", "psllq"),
    NUE_MM(PSRLW, "each", "psrlw"), NUE_MM(PSRLD, "each", "psrld"), NUE_MM(PSRLQ, "each", "psrlq"),
    NUE_MM(PSRAW, "each", "psraw"), NUE_MM(PSRAD, "each", "psrad"),

    NUE_MM(PSHUFB, "twice", "pshufb"),
    NUE_MM(PUNPCKLBW, "each", "punpcklbw"), NUE_MM(PUNPCKLWD, "each", "punpcklwd"), NUE_MM(PUNPCKLDQ, "each", "punpckldq"),
    NUE_MM(PUNPCKHBW, "upper", "punpcklbw"), NUE_MM(PUNPCKHWD, "upper", "punpcklwd"), NUE_MM(PUNPCKHDQ, "upper", "punpckldq"),
    NUE_MM(PACKSSWB, "joined", "packsswb"), NUE_MM(PACKSSDW, "joined", "packssdw"), NUE_MM(PACKUSWB, "joined", "packuswb"),
};
#undef NUE_MM

bool emit_operation(Emit& e) {
    if (!is_mm(e, 0) || e.count() != 2 || e.is_immediate(1)) return false;
    for (const Operation& o : kOperations) {
        if (!e.in.is(o.mnemonic)) continue;
        e.line("x64_set_mm(c, %u, %s<%s>(%s, %s));", index_of(e, 0), o.way, o.helper, mm(e, 0).c_str(), source(e, 1).c_str());
        return true;
    }
    return false;
}

bool emit_shift(Emit& e) {                             // psllw and its kin by an immediate
    if (!is_mm(e, 0) || !e.is_immediate(1)) return false;
    e.line("x64_set_mm(c, %u, x64_mm_shift<x64_%s_imm<0x%x>>(%s));", index_of(e, 0), ZydisMnemonicGetString(e.in.info.mnemonic), immediate_of(e), mm(e, 0).c_str());
    return true;
}
bool emit_pshufw(Emit& e) {                            // half of pshuflw
    e.line("x64_set_mm(c, %u, x64_mm_each<x64_pshuflw<0x%x>>(0, %s));", index_of(e, 0), immediate_of(e), source(e, 1).c_str());
    return true;
}
bool emit_palignr(Emit& e) {
    if (!is_mm(e, 0)) return false;
    e.line("x64_set_mm(c, %u, x64_mm_palignr<0x%x>(%s, %s));", index_of(e, 0), immediate_of(e), mm(e, 0).c_str(), source(e, 1).c_str());
    return true;
}
bool emit_pinsrw(Emit& e) {                            // from a general register, or 16 bits of memory
    if (!is_mm(e, 0)) return false;
    e.line("x64_set_mm(c, %u, x64_mm_pinsrw<0x%x>(%s, uint32_t(%s)));", index_of(e, 0), immediate_of(e), mm(e, 0).c_str(), e.read(1).c_str());
    return true;
}

// To a general register, whose other bits become 0.
bool emit_pextrw(Emit& e) {
    if (!is_mm(e, 1)) return false;
    e.write(0, e.format("x64_mm_pextrw<0x%x>(%s)", immediate_of(e), mm(e, 1).c_str()));
    e.line("x64_mm_state(c);");
    return true;
}
bool emit_pmovmskb(Emit& e) {
    if (!is_mm(e, 1)) return false;
    e.write(0, e.format("x64_mm_pmovmskb(%s)", mm(e, 1).c_str()));
    e.line("x64_mm_state(c);");
    return true;
}

bool emit_move(Emit& e) {                              // movd movq: between MMX registers, from and to memory and general registers
    if (is_mm(e, 0)) {
        e.line("x64_set_mm(c, %u, %s);", index_of(e, 0), source(e, 1).c_str());
        return true;
    }
    if (!is_mm(e, 1)) return false;
    e.write(0, e.format("%s(%s)", Emit::type(e.bits(0)), mm(e, 1).c_str()));
    e.line("x64_mm_state(c);");
    return true;
}
bool emit_movntq(Emit& e) {                            // a plain store: this one promises no order, and code that wants it has an sfence after the last
    e.line("x64_store_plain<uint64_t>(%s, %s);", e.address(0).c_str(), mm(e, 1).c_str());
    e.line("x64_mm_state(c);");
    return true;
}
bool emit_maskmovq(Emit& e) {                          // operand 2 is a hidden one: the memory at rdi, with the segment and the address size of the prefixes
    e.line("x64_maskmovq(%s, %s, %s);", e.address(2).c_str(), mm(e, 0).c_str(), mm(e, 1).c_str());
    e.line("x64_mm_state(c);");
    return true;
}

bool emit_movq2dq(Emit& e) {
    e.line("x64_set_qword(c.v[%u], %s);", e.vector_index(0), mm(e, 1).c_str());
    e.line("x64_mm_state(c);");
    return true;
}
bool emit_movdq2q(Emit& e) { e.line("x64_set_mm(c, %u, x64_low_qword(c.v[%u]));", index_of(e, 0), e.vector_index(1)); return true; }

bool emit_from_integers(Emit& e) {                     // cvtpi2ps cvtpi2pd
    const bool floats = e.in.is(ZYDIS_MNEMONIC_CVTPI2PS);
    e.line("%s(c.v[%u], %s);", floats ? "x64_cvtpi2ps" : "x64_cvtpi2pd", e.vector_index(0), source(e, 1).c_str());
    // cvtpi2pd from memory has nothing to do with the unit. cvtpi2ps, which is older, changes its state from memory too.
    if (floats || is_mm(e, 1)) e.line("x64_mm_state(c);");
    return true;
}
bool emit_to_integers(Emit& e) {                       // cvtps2pi cvtpd2pi, cvttps2pi cvttpd2pi
    e.line("{");
    const std::string from = e.vector(1, is_xmm(e, 1) ? 16 : e.bits(1) / 8);
    e.line("x64_set_mm(c, %u, x64_%s(%s)); }", index_of(e, 0), ZydisMnemonicGetString(e.in.info.mnemonic), from.c_str());
    return true;
}

bool emit_emms(Emit& e) { e.line("x64_emms(c);"); return true; }

}  // namespace

void register_mmx(Registry& r) {
    for (const Operation& o : kOperations) r.add(o.mnemonic, &emit_operation);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_PSLLW, ZYDIS_MNEMONIC_PSLLD, ZYDIS_MNEMONIC_PSLLQ, ZYDIS_MNEMONIC_PSRLW, ZYDIS_MNEMONIC_PSRLD, ZYDIS_MNEMONIC_PSRLQ, ZYDIS_MNEMONIC_PSRAW,
                                  ZYDIS_MNEMONIC_PSRAD})
        r.add(m, &emit_shift);
    r.add(ZYDIS_MNEMONIC_PSHUFW, &emit_pshufw);
    r.add(ZYDIS_MNEMONIC_PALIGNR, &emit_palignr);
    r.add(ZYDIS_MNEMONIC_PINSRW, &emit_pinsrw);
    r.add(ZYDIS_MNEMONIC_PEXTRW, &emit_pextrw);
    r.add(ZYDIS_MNEMONIC_PMOVMSKB, &emit_pmovmskb);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_MOVD, ZYDIS_MNEMONIC_MOVQ}) r.add(m, &emit_move);
    r.add(ZYDIS_MNEMONIC_MOVNTQ, &emit_movntq);
    r.add(ZYDIS_MNEMONIC_MASKMOVQ, &emit_maskmovq);
    r.add(ZYDIS_MNEMONIC_MOVQ2DQ, &emit_movq2dq);
    r.add(ZYDIS_MNEMONIC_MOVDQ2Q, &emit_movdq2q);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTPI2PS, ZYDIS_MNEMONIC_CVTPI2PD}) r.add(m, &emit_from_integers);
    for (const ZydisMnemonic m : {ZYDIS_MNEMONIC_CVTPS2PI, ZYDIS_MNEMONIC_CVTPD2PI, ZYDIS_MNEMONIC_CVTTPS2PI, ZYDIS_MNEMONIC_CVTTPD2PI}) r.add(m, &emit_to_integers);
    r.add(ZYDIS_MNEMONIC_EMMS, &emit_emms);
}

}  // namespace nue::x64recomp
