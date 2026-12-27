#include "recomp/emit_simd.hpp"

// SSE: moves and what only rearranges lanes. An address that is not a multiple of 16 is no fault here, so movaps and movups are one.
namespace nue::legacy::x86::tool {
namespace {

// movlps and movhps move 64 bits between memory and one half; the other half stays.
bool move_half(Emitter& e, const char* helper, unsigned half) {
    const ZydisDecodedOperand &d = e.i.op[0], &s = e.i.op[1];
    if (is_register(d)) e.line("{0} = {1}({0}, {2});", xmm(d), helper, e.value_as("uint64_t", s));
    else e.store("uint64_t", d, e.address(d), fmt::format("{}.q[{}]", xmm(s), half));
    return true;
}
bool move_scalar(Emitter& e) {
    const ZydisDecodedOperand &d = e.i.op[0], &s = e.i.op[1];
    if (is_memory(d)) e.store("uint32_t", d, e.address(d), xmm(s) + ".u[0]");
    else if (is_memory(s)) e.line("{} = sse_load_scalar({});", xmm(d), e.value_as("uint32_t", s));
    else e.line("{0} = sse_scalar_bits({0}, {1}.u[0]);", xmm(d), xmm(s));
    return true;
}

}  // namespace

bool emit_sse_move(Emitter& e) {
    const Insn& i = e.i;
    if (!is_simd(i)) return false;
    const ZydisDecodedOperand &d = i.op[0], &s = i.op[1];
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_MOVAPS: case ZYDIS_MNEMONIC_MOVUPS: case ZYDIS_MNEMONIC_MOVNTPS:
        if (is_register(d)) e.line("{} = {};", xmm(d), xmm_source(e, s));
        else e.store("X86Xmm", d, e.address(d), xmm(s));
        return true;
    case ZYDIS_MNEMONIC_MOVSS: return move_scalar(e);
    case ZYDIS_MNEMONIC_MOVLPS: return move_half(e, "sse_low", 0);
    case ZYDIS_MNEMONIC_MOVHPS: return move_half(e, "sse_high", 1);
    case ZYDIS_MNEMONIC_MOVHLPS: e.line("{0} = sse_low({0}, {1}.q[1]);", xmm(d), xmm(s)); return true;
    case ZYDIS_MNEMONIC_MOVLHPS: e.line("{0} = sse_high({0}, {1}.q[0]);", xmm(d), xmm(s)); return true;
    case ZYDIS_MNEMONIC_MOVMSKPS: e.assign(d, fmt::format("sse_movmskps({})", xmm(s))); return true;
    case ZYDIS_MNEMONIC_SHUFPS: e.line("{0} = sse_shufps<0x{1:X}u>({0}, {2});", xmm(d), immediate(i.op[2]), xmm_source(e, s)); return true;
    case ZYDIS_MNEMONIC_UNPCKLPS: e.line("{0} = sse_unpcklps({0}, {1});", xmm(d), xmm_source(e, s)); return true;
    case ZYDIS_MNEMONIC_UNPCKHPS: e.line("{0} = sse_unpckhps({0}, {1});", xmm(d), xmm_source(e, s)); return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
