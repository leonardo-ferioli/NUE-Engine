#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

bool emit_flags(Emitter& e) {
    switch (e.i.mnemonic()) {
    case ZYDIS_MNEMONIC_LAHF: e.line("x86_lahf(ctx, f);"); return true;
    case ZYDIS_MNEMONIC_SAHF: e.line("x86_sahf(ctx, f);"); return true;
    case ZYDIS_MNEMONIC_SALC: e.line("ctx.eax.l = f.cf ? 0xFF : 0;"); return true;
    case ZYDIS_MNEMONIC_CLC: e.line("f.cf = 0;"); return true;
    case ZYDIS_MNEMONIC_STC: e.line("f.cf = 1;"); return true;
    case ZYDIS_MNEMONIC_CMC: e.line("f.cf ^= 1u;"); return true;
    case ZYDIS_MNEMONIC_CLD: e.line("ctx.eflags &= ~uint32_t(X86_DF);"); return true;
    case ZYDIS_MNEMONIC_STD: e.line("ctx.eflags |= X86_DF;"); return true;
    case ZYDIS_MNEMONIC_CLI: e.line("x86_set_interrupts(ctx, false);"); return true;
    case ZYDIS_MNEMONIC_STI:
        e.line("x86_set_interrupts(ctx, true);");
        e.line("X86_SAFEPOINT();");
        return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
