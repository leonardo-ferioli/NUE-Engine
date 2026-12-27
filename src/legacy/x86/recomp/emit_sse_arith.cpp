#include "recomp/emit_simd.hpp"

// SSE: arithmetic, estimates and logic. The ss forms read 32 bits of memory and keep the upper three lanes of the destination.
namespace nue::legacy::x86::tool {

bool emit_sse_arith(Emitter& e) {
    const Insn& i = e.i;
    if (!is_simd(i)) return false;
    const ZydisDecodedOperand &d = i.op[0], &s = i.op[1];
    const auto packed = [&](const char* helper) { e.line("{0} = {1}({0}, {2});", xmm(d), helper, xmm_source(e, s)); return true; };
    const auto packed_one = [&](const char* helper) { e.line("{} = {}({});", xmm(d), helper, xmm_source(e, s)); return true; };
    const auto scalar = [&](const char* helper) { e.line("{0} = {1}({0}, {2});", xmm(d), helper, float_source(e, s)); return true; };
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_ADDPS: return packed("sse_addps");
    case ZYDIS_MNEMONIC_SUBPS: return packed("sse_subps");
    case ZYDIS_MNEMONIC_MULPS: return packed("sse_mulps");
    case ZYDIS_MNEMONIC_DIVPS: return packed("sse_divps");
    case ZYDIS_MNEMONIC_MINPS: return packed("sse_minps");
    case ZYDIS_MNEMONIC_MAXPS: return packed("sse_maxps");
    case ZYDIS_MNEMONIC_ANDPS: return packed("sse_andps");
    case ZYDIS_MNEMONIC_ANDNPS: return packed("sse_andnps");
    case ZYDIS_MNEMONIC_ORPS: return packed("sse_orps");
    case ZYDIS_MNEMONIC_XORPS: return packed("sse_xorps");
    case ZYDIS_MNEMONIC_SQRTPS: return packed_one("sse_sqrtps");
    case ZYDIS_MNEMONIC_RCPPS: return packed_one("sse_rcpps");
    case ZYDIS_MNEMONIC_RSQRTPS: return packed_one("sse_rsqrtps");
    case ZYDIS_MNEMONIC_ADDSS: return scalar("sse_addss");
    case ZYDIS_MNEMONIC_SUBSS: return scalar("sse_subss");
    case ZYDIS_MNEMONIC_MULSS: return scalar("sse_mulss");
    case ZYDIS_MNEMONIC_DIVSS: return scalar("sse_divss");
    case ZYDIS_MNEMONIC_MINSS: return scalar("sse_minss");
    case ZYDIS_MNEMONIC_MAXSS: return scalar("sse_maxss");
    case ZYDIS_MNEMONIC_SQRTSS: return scalar("sse_sqrtss");
    case ZYDIS_MNEMONIC_RCPSS: return scalar("sse_rcpss");
    case ZYDIS_MNEMONIC_RSQRTSS: return scalar("sse_rsqrtss");
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
