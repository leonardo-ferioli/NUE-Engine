#include "recomp/emit_simd.hpp"

// MMX, with what the Pentium III added to it. emms is with the x87 instructions.
namespace nue::legacy::x86::tool {
namespace {

// d = d op s, s an mm register or memory; the count of a shift may also be an immediate.
const char* two_operands(ZydisMnemonic m) {
    switch (m) {
    case ZYDIS_MNEMONIC_PADDB: return "mmx_paddb";
    case ZYDIS_MNEMONIC_PADDW: return "mmx_paddw";
    case ZYDIS_MNEMONIC_PADDD: return "mmx_paddd";
    case ZYDIS_MNEMONIC_PADDSB: return "mmx_paddsb";
    case ZYDIS_MNEMONIC_PADDSW: return "mmx_paddsw";
    case ZYDIS_MNEMONIC_PADDUSB: return "mmx_paddusb";
    case ZYDIS_MNEMONIC_PADDUSW: return "mmx_paddusw";
    case ZYDIS_MNEMONIC_PSUBB: return "mmx_psubb";
    case ZYDIS_MNEMONIC_PSUBW: return "mmx_psubw";
    case ZYDIS_MNEMONIC_PSUBD: return "mmx_psubd";
    case ZYDIS_MNEMONIC_PSUBSB: return "mmx_psubsb";
    case ZYDIS_MNEMONIC_PSUBSW: return "mmx_psubsw";
    case ZYDIS_MNEMONIC_PSUBUSB: return "mmx_psubusb";
    case ZYDIS_MNEMONIC_PSUBUSW: return "mmx_psubusw";
    case ZYDIS_MNEMONIC_PMULLW: return "mmx_pmullw";
    case ZYDIS_MNEMONIC_PMULHW: return "mmx_pmulhw";
    case ZYDIS_MNEMONIC_PMULHUW: return "mmx_pmulhuw";
    case ZYDIS_MNEMONIC_PMADDWD: return "mmx_pmaddwd";
    case ZYDIS_MNEMONIC_PCMPEQB: return "mmx_pcmpeqb";
    case ZYDIS_MNEMONIC_PCMPEQW: return "mmx_pcmpeqw";
    case ZYDIS_MNEMONIC_PCMPEQD: return "mmx_pcmpeqd";
    case ZYDIS_MNEMONIC_PCMPGTB: return "mmx_pcmpgtb";
    case ZYDIS_MNEMONIC_PCMPGTW: return "mmx_pcmpgtw";
    case ZYDIS_MNEMONIC_PCMPGTD: return "mmx_pcmpgtd";
    case ZYDIS_MNEMONIC_PAND: return "mmx_pand";
    case ZYDIS_MNEMONIC_PANDN: return "mmx_pandn";
    case ZYDIS_MNEMONIC_POR: return "mmx_por";
    case ZYDIS_MNEMONIC_PXOR: return "mmx_pxor";
    case ZYDIS_MNEMONIC_PSLLW: return "mmx_psllw";
    case ZYDIS_MNEMONIC_PSLLD: return "mmx_pslld";
    case ZYDIS_MNEMONIC_PSLLQ: return "mmx_psllq";
    case ZYDIS_MNEMONIC_PSRLW: return "mmx_psrlw";
    case ZYDIS_MNEMONIC_PSRLD: return "mmx_psrld";
    case ZYDIS_MNEMONIC_PSRLQ: return "mmx_psrlq";
    case ZYDIS_MNEMONIC_PSRAW: return "mmx_psraw";
    case ZYDIS_MNEMONIC_PSRAD: return "mmx_psrad";
    case ZYDIS_MNEMONIC_PACKSSWB: return "mmx_packsswb";
    case ZYDIS_MNEMONIC_PACKSSDW: return "mmx_packssdw";
    case ZYDIS_MNEMONIC_PACKUSWB: return "mmx_packuswb";
    case ZYDIS_MNEMONIC_PUNPCKLBW: return "mmx_punpcklbw";
    case ZYDIS_MNEMONIC_PUNPCKLWD: return "mmx_punpcklwd";
    case ZYDIS_MNEMONIC_PUNPCKLDQ: return "mmx_punpckldq";
    case ZYDIS_MNEMONIC_PUNPCKHBW: return "mmx_punpckhbw";
    case ZYDIS_MNEMONIC_PUNPCKHWD: return "mmx_punpckhwd";
    case ZYDIS_MNEMONIC_PUNPCKHDQ: return "mmx_punpckhdq";
    case ZYDIS_MNEMONIC_PAVGB: return "mmx_pavgb";
    case ZYDIS_MNEMONIC_PAVGW: return "mmx_pavgw";
    case ZYDIS_MNEMONIC_PSADBW: return "mmx_psadbw";
    case ZYDIS_MNEMONIC_PMINUB: return "mmx_pminub";
    case ZYDIS_MNEMONIC_PMAXUB: return "mmx_pmaxub";
    case ZYDIS_MNEMONIC_PMINSW: return "mmx_pminsw";
    case ZYDIS_MNEMONIC_PMAXSW: return "mmx_pmaxsw";
    default: return nullptr;
    }
}

bool is_mm(const ZydisDecodedOperand& o) { return is_register(o) && o.reg.value >= ZYDIS_REGISTER_MM0 && o.reg.value <= ZYDIS_REGISTER_MM7; }

// maskmovq stores through edi, or di, in ds or the segment of a prefix: Zydis gives that place as an operand behind the visible ones.
bool store_masked(Emitter& e) {
    const Insn& i = e.i;
    for (unsigned n = i.operands(); n < i.d.operand_count; ++n) {
        if (!is_memory(i.op[n])) continue;
        e.line("mmx_maskmovq(ctx, base, {}, {}, {});", e.address(i.op[n]), mm(i.op[0]), mm(i.op[1]));
        return true;
    }
    return false;
}

}  // namespace

bool emit_mmx(Emitter& e) {
    const Insn& i = e.i;
    if (!is_simd(i)) return false;
    const ZydisDecodedOperand &d = i.op[0], &s = i.op[1];
    if (const char* helper = two_operands(i.mnemonic())) {
        e.line("{0} = {1}({0}, {2});", mm(d), helper, is_immediate(s) ? fmt::format("{}u", immediate(s)) : mm_source(e, s));
        uses_mmx(e);
        return true;
    }
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_MOVD:                                                       // into an mm register the upper half becomes 0
        if (is_mm(d)) e.line("{} = {};", mm(d), e.value(s));
        else e.assign(d, fmt::format("uint32_t({})", mm(s)));
        break;
    case ZYDIS_MNEMONIC_MOVQ: case ZYDIS_MNEMONIC_MOVNTQ:                           // movntq goes round the caches, to the same place
        if (is_register(d)) e.line("{} = {};", mm(d), mm_source(e, s));
        else e.assign(d, mm(s));
        break;
    case ZYDIS_MNEMONIC_MASKMOVQ: if (!store_masked(e)) return false; break;
    case ZYDIS_MNEMONIC_PSHUFW: e.line("{} = mmx_pshufw<0x{:X}u>({});", mm(d), immediate(i.op[2]), mm_source(e, s)); break;
    case ZYDIS_MNEMONIC_PEXTRW: e.assign(d, fmt::format("mmx_pextrw<{}u>({})", immediate(i.op[2]), mm(s))); break;
    case ZYDIS_MNEMONIC_PINSRW: e.line("{0} = mmx_pinsrw<{1}u>({0}, {2});", mm(d), immediate(i.op[2]), e.value(s)); break;       // a whole register, or 16 bits of memory
    case ZYDIS_MNEMONIC_PMOVMSKB: e.assign(d, fmt::format("mmx_pmovmskb({})", mm(s))); break;
    default: return false;
    }
    uses_mmx(e);
    return true;
}

}  // namespace nue::legacy::x86::tool
