#include "recomp/emitter.hpp"

namespace nue::legacy::x86::tool {
namespace {
// lds les lfs lgs lss: a pointer of the size of the register, and behind it a selector.
bool emit_far_pointer(Emitter& e, unsigned segment) {
    const Insn& i = e.i;
    const unsigned bits = i.op[0].size;
    e.line("const uint32_t a = {};", e.address(i.op[1]));
    e.line("const uint16_t s = {};", e.load("uint16_t", i.op[1], fmt::format("a + {}u", bits / 8)));
    e.assign(i.op[0], e.load(Emitter::type(bits), i.op[1], "a"));
    e.line("ctx.seg[{}] = s;", segment);
    return true;
}
}  // namespace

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
    case ZYDIS_MNEMONIC_BSWAP:                                                                                         // of 16 bits: the processor gives 0
        if (i.op[0].size == 16) e.assign(i.op[0], "0");
        else e.line("{0} = __builtin_bswap32({0});", e.value(i.op[0]));
        return true;
    case ZYDIS_MNEMONIC_XLAT: {                                                                                       // al = [ebx + al]
        const char* const segment = i.has(ZYDIS_ATTRIB_HAS_SEGMENT_FS) ? "ctx.fs_base + " : i.has(ZYDIS_ATTRIB_HAS_SEGMENT_GS) ? "ctx.gs_base + " : "";
        e.line("ctx.eax.l = X86_LOAD(uint8_t, {}{});", segment, i.d.address_width == 16 ? "uint32_t(uint16_t(ctx.ebx.u16 + ctx.eax.l))" : "ctx.ebx.u32 + ctx.eax.l");
        return true;
    }
    case ZYDIS_MNEMONIC_LES: return emit_far_pointer(e, 0);
    case ZYDIS_MNEMONIC_LSS: return emit_far_pointer(e, 2);
    case ZYDIS_MNEMONIC_LDS: return emit_far_pointer(e, 3);
    case ZYDIS_MNEMONIC_LFS: return emit_far_pointer(e, 4);
    case ZYDIS_MNEMONIC_LGS: return emit_far_pointer(e, 5);
    case ZYDIS_MNEMONIC_NOP: case ZYDIS_MNEMONIC_PAUSE: return true;                                                   // pause is rep nop: this processor sees a nop
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
