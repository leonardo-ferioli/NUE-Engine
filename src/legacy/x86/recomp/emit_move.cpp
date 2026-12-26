#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {

bool emit_move(Emitter& e) {
    const Insn& i = e.i;
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_MOV:
        if (is_register(i.op[0]) && i.op[0].reg.value >= ZYDIS_REGISTER_CR0) return false;                          // control and debug registers: emit_system
        if (is_register(i.op[1]) && i.op[1].reg.value >= ZYDIS_REGISTER_CR0) return false;
        e.assign(i.op[0], e.value(i.op[1]));
        return true;
    case ZYDIS_MNEMONIC_MOVZX:
        e.assign(i.op[0], e.value(i.op[1]));
        return true;
    case ZYDIS_MNEMONIC_MOVSX:
        e.assign(i.op[0], fmt::format("{}({}({}))", Emitter::type(i.op[0].size), Emitter::signed_type(i.op[1].size), e.value(i.op[1])));
        return true;
    case ZYDIS_MNEMONIC_LEA:
        e.assign(i.op[0], i.op[0].size == 16 ? fmt::format("uint16_t({})", e.address(i.op[1])) : e.address(i.op[1]));
        return true;
    case ZYDIS_MNEMONIC_XCHG:                                                                                         // with memory: emit_atomic
        if (is_memory(i.op[0]) || is_memory(i.op[1])) return false;
        e.line("const {} t = {};", Emitter::type(i.op[0].size), e.value(i.op[0]));
        e.assign(i.op[0], e.value(i.op[1]));
        e.assign(i.op[1], "t");
        return true;
    case ZYDIS_MNEMONIC_CBW: e.line("ctx.eax.u16 = uint16_t(int8_t(ctx.eax.l));"); return true;
    case ZYDIS_MNEMONIC_CWDE: e.line("ctx.eax.u32 = uint32_t(int32_t(ctx.eax.s16));"); return true;
    case ZYDIS_MNEMONIC_CWD: e.line("ctx.edx.u16 = uint16_t(ctx.eax.s16 >> 15);"); return true;
    case ZYDIS_MNEMONIC_CDQ: e.line("ctx.edx.u32 = uint32_t(ctx.eax.s32 >> 31);"); return true;
    case ZYDIS_MNEMONIC_BSWAP: e.line("{0} = __builtin_bswap32({0});", e.value(i.op[0])); return true;
    case ZYDIS_MNEMONIC_NOP: return true;
    default: return false;                                                                                            // xlat: package x86-integer
    }
}

}  // namespace nue::legacy::x86::tool
