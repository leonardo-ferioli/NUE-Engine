#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

bool emit_stack(Emitter& e) {
    const Insn& i = e.i;
    const bool wide = i.d.operand_width != 16;
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_PUSH:
        if (is_immediate(i.op[0])) { e.line("X86_PUSH{}(0x{:X}u);", wide ? 32 : 16, wide ? uint32_t(i.op[0].imm.value.u) : uint32_t(i.op[0].imm.value.u & 0xFFFF)); return true; }
        e.line("const {} v = {};", wide ? "uint32_t" : "uint16_t", e.value(i.op[0]));     // read before esp moves: push esp, push [esp + n]
        e.line("X86_PUSH{}(v);", wide ? 32 : 16);
        return true;
    case ZYDIS_MNEMONIC_POP:
        e.line("const {0} v = X86_POP{1}();", wide ? "uint32_t" : "uint16_t", wide ? 32 : 16);
        e.assign(i.op[0], "v");                                                            // the address of pop [esp + n] is computed after esp moved
        return true;
    case ZYDIS_MNEMONIC_LEAVE:
        e.line("ctx.esp.u32 = ctx.ebp.u32;");
        e.line("ctx.ebp.u32 = X86_POP32();");
        return true;
    default: return false;                                                                 // pushad popad pushfd popfd enter: package x86-integer
    }
}

}  // namespace nue::legacy::x86::tool
