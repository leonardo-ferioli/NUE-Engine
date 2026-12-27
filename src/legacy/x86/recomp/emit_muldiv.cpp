#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

bool emit_muldiv(Emitter& e) {
    const Insn& i = e.i;
    const unsigned bits = i.op[0].size;
    const auto divide = [&](const char* helper) {
        e.line("const uint32_t fault = {}<{}>(ctx, {});", helper, Emitter::type(bits), e.value(i.op[0]));
        e.line("if (fault) [[unlikely]] {{ x86_save_flags(ctx, f); X86_RAISE(0x{:X}u, fault); x86_load_flags(ctx, f); }}", i.address);
        return true;
    };
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_MUL: e.line("{};", e.call("x86_mul", bits, {"ctx", e.value(i.op[0])})); return true;
    case ZYDIS_MNEMONIC_IMUL:
        if (i.operands() == 1) e.line("{};", e.call("x86_imul", bits, {"ctx", e.value(i.op[0])}));
        else e.assign(i.op[0], e.call("x86_imul", bits, {e.value(i.op[i.operands() - 2]), e.value(i.op[i.operands() - 1])}));      // r = r * r/m, or r = r/m * immediate
        return true;
    case ZYDIS_MNEMONIC_DIV: return divide("x86_div");
    case ZYDIS_MNEMONIC_IDIV: return divide("x86_idiv");
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
