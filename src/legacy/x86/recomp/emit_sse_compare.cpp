#include "recomp/emit_simd.hpp"

// SSE: compares, into masks and into the flags. Predicates above 7 came with later processors; cmpps with one of them stays untranslated.
namespace nue::legacy::x86::tool {

bool emit_sse_compare(Emitter& e) {
    const Insn& i = e.i;
    if (!is_simd(i)) return false;
    const ZydisDecodedOperand &d = i.op[0], &s = i.op[1];
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_CMPPS:
        if (immediate(i.op[2]) > 7) return false;
        e.line("{0} = sse_cmpps<{1}u>({0}, {2});", xmm(d), immediate(i.op[2]), xmm_source(e, s));
        return true;
    case ZYDIS_MNEMONIC_CMPSS:
        if (immediate(i.op[2]) > 7) return false;
        e.line("{0} = sse_cmpss<{1}u>({0}, {2});", xmm(d), immediate(i.op[2]), float_source(e, s));
        return true;
    case ZYDIS_MNEMONIC_COMISS: case ZYDIS_MNEMONIC_UCOMISS:
        e.line("sse_comiss<0x{:X}u>(f, {}.f[0], {});", e.needed(), xmm(d), float_source(e, s));
        return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
