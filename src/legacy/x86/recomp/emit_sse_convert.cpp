#include "recomp/emit_simd.hpp"

// SSE: between floats and 32-bit integers. Those with an mm register put the x87 unit in MMX state. cvtpi2ps from memory touches none and leaves the unit as it is:
// Intel's present manual says otherwise, the processors do it so (tests/legacy/x86/simd/processor.cpp), and code that uses it that way has no emms behind it.
namespace nue::legacy::x86::tool {

bool emit_sse_convert(Emitter& e) {
    const Insn& i = e.i;
    if (!is_simd(i)) return false;
    const ZydisDecodedOperand &d = i.op[0], &s = i.op[1];
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_CVTSI2SS: e.line("{0} = sse_cvtsi2ss({0}, {1});", xmm(d), e.value(s)); return true;
    case ZYDIS_MNEMONIC_CVTSS2SI: e.assign(d, fmt::format("sse_cvtss2si({})", float_source(e, s))); return true;
    case ZYDIS_MNEMONIC_CVTTSS2SI: e.assign(d, fmt::format("sse_cvttss2si({})", float_source(e, s))); return true;
    case ZYDIS_MNEMONIC_CVTPI2PS: e.line("{0} = sse_cvtpi2ps({0}, {1});", xmm(d), mm_source(e, s)); if (is_memory(s)) return true; break;
    case ZYDIS_MNEMONIC_CVTPS2PI: e.line("{} = sse_cvtps2pi({});", mm(d), pair_source(e, s)); break;
    case ZYDIS_MNEMONIC_CVTTPS2PI: e.line("{} = sse_cvttps2pi({});", mm(d), pair_source(e, s)); break;
    default: return false;
    }
    uses_mmx(e);
    return true;
}

}  // namespace nue::legacy::x86::tool
