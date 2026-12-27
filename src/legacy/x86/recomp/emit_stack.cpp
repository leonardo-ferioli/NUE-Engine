#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

bool emit_stack(Emitter& e) {
    const Insn& i = e.i;
    const bool wide = i.d.operand_width != 16;
    const char* const type = wide ? "uint32_t" : "uint16_t";
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_PUSH:
        if (is_immediate(i.op[0])) { e.line("X86_PUSH{}(0x{:X}u);", wide ? 32 : 16, wide ? uint32_t(i.op[0].imm.value.u) : uint32_t(i.op[0].imm.value.u & 0xFFFF)); return true; }
        e.line("const {} v = {};", type, e.value(i.op[0]));                                // read before esp moves: push esp, push [esp + n]. A selector is extended with zeros
        e.line("X86_PUSH{}(v);", wide ? 32 : 16);
        return true;
    case ZYDIS_MNEMONIC_POP:
        e.line("const {0} v = X86_POP{1}();", type, wide ? 32 : 16);
        if (is_register(i.op[0]) && i.op[0].reg.value >= ZYDIS_REGISTER_ES && i.op[0].reg.value <= ZYDIS_REGISTER_GS) e.assign(i.op[0], "uint16_t(v)");
        else e.assign(i.op[0], "v");                                                       // the address of pop [esp + n] is computed after esp moved
        return true;
    case ZYDIS_MNEMONIC_PUSHAD: case ZYDIS_MNEMONIC_PUSHA: e.line("x86_pusha<{}>(ctx, base);", type); return true;
    case ZYDIS_MNEMONIC_POPAD: case ZYDIS_MNEMONIC_POPA: e.line("x86_popa<{}>(ctx, base);", type); return true;
    case ZYDIS_MNEMONIC_PUSHFD: case ZYDIS_MNEMONIC_PUSHF: e.line("x86_pushf<{}>(ctx, base, f);", type); return true;
    case ZYDIS_MNEMONIC_POPFD: case ZYDIS_MNEMONIC_POPF:
        e.line("x86_popf<{}>(ctx, base, f);", type);
        e.line("X86_SAFEPOINT();");                                                        // pushfd, cli, ..., popfd is how a critical section ends
        return true;
    case ZYDIS_MNEMONIC_ENTER:
        e.line("x86_enter<{}>(ctx, base, {}u, {}u);", type, uint32_t(i.d.raw.imm[0].value.u) & 0xFFFF, uint32_t(i.d.raw.imm[1].value.u) & 31);
        return true;
    case ZYDIS_MNEMONIC_LEAVE:
        e.line("ctx.esp.u32 = ctx.ebp.u32;");
        if (wide) e.line("ctx.ebp.u32 = X86_POP32();");
        else e.line("ctx.ebp.u16 = X86_POP16();");
        return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
