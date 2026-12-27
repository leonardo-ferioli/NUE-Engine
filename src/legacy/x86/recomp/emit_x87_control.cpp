#include "recomp/emit_x87.hpp"

#include "nue_legacy/x86/x87.h"

// Control and status words, the environment and its images, the stack pointer and the tags, MXCSR, emms.
namespace nue::legacy::x86::tool {
namespace {

// An image goes through a buffer, because the address may be any, and two bytes at a time, because the sizes are 14, 28, 94, 108 and 512.
void store_image(Emitter& e, const char* helper, unsigned bytes, bool with_size) {
    const ZydisDecodedOperand& o = e.i.op[0];
    e.line("const uint32_t a = {};", e.address(o));
    e.line("uint8_t t[{}];", bytes);
    if (with_size) e.line("{}(ctx, t, {}u);", helper, bytes);
    else e.line("{}(ctx, t);", helper);
    e.line("for (uint32_t n = 0; n < {}u; n += 2)", bytes);
    e.store("uint16_t", o, "a + n", "x87_word(t, n)");
}
void load_image(Emitter& e, const char* helper, unsigned bytes, bool with_size) {
    const ZydisDecodedOperand& o = e.i.op[0];
    e.line("const uint32_t a = {};", e.address(o));
    e.line("uint8_t t[{}];", bytes);
    e.line("for (uint32_t n = 0; n < {}u; n += 2) x87_set_word(t, n, {});", bytes, e.load("uint16_t", o, "a + n"));
    if (with_size) e.line("{}(ctx, t, {}u);", helper, bytes);
    else e.line("{}(ctx, t);", helper);
}

}  // namespace

bool emit_x87_control(Emitter& e) {
    const Insn& i = e.i;
    const ZydisDecodedOperand& o = i.op[0];
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_FLDCW: e.line("x87_fldcw(ctx, {});", e.value(o)); return true;
    case ZYDIS_MNEMONIC_FNSTCW: e.assign(o, "ctx.fcw"); return true;
    case ZYDIS_MNEMONIC_FNSTSW: e.assign(o, "x87_fnstsw(ctx)"); return true;                       // to ax or to memory
    case ZYDIS_MNEMONIC_FNCLEX: e.line("x87_fnclex(ctx);"); return true;
    case ZYDIS_MNEMONIC_FNINIT: e.line("x87_fninit(ctx);"); return true;
    case ZYDIS_MNEMONIC_FWAIT: e.line("x87_fwait(ctx, 0x{:X}u);", i.address); return true;
    case ZYDIS_MNEMONIC_FNSTENV: store_image(e, "x87_fnstenv", o.size / 8, true); return true;
    case ZYDIS_MNEMONIC_FLDENV: load_image(e, "x87_fldenv", o.size / 8, true); return true;
    case ZYDIS_MNEMONIC_FNSAVE: store_image(e, "x87_fnsave", o.size / 8, true); return true;
    case ZYDIS_MNEMONIC_FRSTOR: load_image(e, "x87_frstor", o.size / 8, true); return true;
    case ZYDIS_MNEMONIC_FXSAVE: store_image(e, "x87_fxsave", kFxsaveBytes, false); return true;      // the rest of the 512 bytes stays as it is
    case ZYDIS_MNEMONIC_FXRSTOR: load_image(e, "x87_fxrstor", kFxsaveBytes, false); return true;
    case ZYDIS_MNEMONIC_FFREE: e.line("x87_ffree(ctx, {});", st(o)); return true;
    case ZYDIS_MNEMONIC_FFREEP: e.line("x87_ffree(ctx, {});", st(o)); e.line("x87_pop(ctx);"); return true;
    case ZYDIS_MNEMONIC_FINCSTP: e.line("x87_fincstp(ctx);"); return true;
    case ZYDIS_MNEMONIC_FDECSTP: e.line("x87_fdecstp(ctx);"); return true;
    case ZYDIS_MNEMONIC_LDMXCSR: e.line("x86_ldmxcsr(ctx, {});", e.value(o)); return true;
    case ZYDIS_MNEMONIC_STMXCSR: e.assign(o, "ctx.mxcsr"); return true;
    case ZYDIS_MNEMONIC_EMMS: e.line("x87_emms(ctx);"); return true;
    case ZYDIS_MNEMONIC_FNOP: case ZYDIS_MNEMONIC_FENI8087_NOP: case ZYDIS_MNEMONIC_FDISI8087_NOP: case ZYDIS_MNEMONIC_FSETPM287_NOP: return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
