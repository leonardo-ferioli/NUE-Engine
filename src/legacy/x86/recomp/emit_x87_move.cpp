#include "recomp/emit_x87.hpp"

// fld fst fstp, fild fist fistp, the constants, fbld fbstp, fxch, fcmovcc.
namespace nue::legacy::x86::tool {
namespace {

void load_ten_bytes(Emitter& e, const char* helper) {
    const ZydisDecodedOperand& o = e.i.op[0];
    e.line("const uint32_t a = {};", e.address(o));
    e.line("const uint64_t lo = {};", e.load("uint64_t", o, "a"));
    e.line("{}(ctx, lo, {});", helper, e.load("uint16_t", o, "a + 8u"));
}
void store_ten_bytes(Emitter& e, const char* helper) {
    const ZydisDecodedOperand& o = e.i.op[0];
    e.line("const uint32_t a = {};", e.address(o));
    e.line("const X87Tbyte t = {}(ctx);", helper);
    e.store("uint64_t", o, "a", "t.lo");
    e.store("uint16_t", o, "a + 8u", "t.hi");
}

void store(Emitter& e, bool pops) {
    const ZydisDecodedOperand& o = e.i.op[0];
    if (is_register(o)) {
        if (st(o)) e.line("x87_fst_st(ctx, {});", st(o));
        else e.line("x87_fst_st0(ctx);");
    } else if (o.size == 80) store_ten_bytes(e, "x87_fst_f80");
    else if (o.size == 64) e.store("double", o, e.address(o), "x87_fst_f64(ctx)");
    else e.store("float", o, e.address(o), "x87_fst_f32(ctx)");
    if (pops) e.line("x87_pop(ctx);");
}
void store_integer(Emitter& e, bool pops) {
    const ZydisDecodedOperand& o = e.i.op[0];
    e.store(Emitter::type(o.size), o, e.address(o), fmt::format("{}(x87_fist<{}>(ctx))", Emitter::type(o.size), Emitter::signed_type(o.size)));
    if (pops) e.line("x87_pop(ctx);");
}

bool constant(Emitter& e, const char* value) { e.line("x87_push(ctx, {});", value); return true; }
bool constant(Emitter& e, const char* nearest, bool above) { e.line("x87_fld_constant(ctx, {}, {});", nearest, above); return true; }
bool move_if(Emitter& e, const char* condition) { e.line("x87_fcmov(ctx, {}, {});", st(e.i.op[1]), condition); return true; }

}  // namespace

bool emit_x87_move(Emitter& e) {
    const Insn& i = e.i;
    const ZydisDecodedOperand& o = i.op[0];
    switch (i.mnemonic()) {
    case ZYDIS_MNEMONIC_FLD:
        if (is_register(o)) e.line("x87_fld_st(ctx, {});", st(o));
        else if (o.size == 80) load_ten_bytes(e, "x87_fld_f80");
        else e.line("x87_fld(ctx, {});", x87_real(e, o));
        return true;
    case ZYDIS_MNEMONIC_FST: store(e, false); return true;
    case ZYDIS_MNEMONIC_FSTP: store(e, true); return true;
    case ZYDIS_MNEMONIC_FSTPNCE: e.line("x87_fstpnce(ctx, {});", st(o)); e.line("x87_pop(ctx);"); return true;
    case ZYDIS_MNEMONIC_FILD:
        if (o.size == 64) e.line("x87_fild64(ctx, int64_t({}));", e.value(o));
        else e.line("x87_push(ctx, {});", x87_integer(e, o));
        return true;
    case ZYDIS_MNEMONIC_FIST: store_integer(e, false); return true;
    case ZYDIS_MNEMONIC_FISTP: store_integer(e, true); return true;
    case ZYDIS_MNEMONIC_FBLD: load_ten_bytes(e, "x87_fbld"); return true;
    case ZYDIS_MNEMONIC_FBSTP: store_ten_bytes(e, "x87_fbst"); e.line("x87_pop(ctx);"); return true;
    case ZYDIS_MNEMONIC_FLD1: return constant(e, "1.0");
    case ZYDIS_MNEMONIC_FLDZ: return constant(e, "0.0");
    case ZYDIS_MNEMONIC_FLDPI: return constant(e, "kX87Pi", true);
    case ZYDIS_MNEMONIC_FLDL2T: return constant(e, "kX87L2T", true);
    case ZYDIS_MNEMONIC_FLDL2E: return constant(e, "kX87L2E", true);
    case ZYDIS_MNEMONIC_FLDLG2: return constant(e, "kX87Lg2", false);
    case ZYDIS_MNEMONIC_FLDLN2: return constant(e, "kX87Ln2", true);
    case ZYDIS_MNEMONIC_FXCH: e.line("x87_fxch(ctx, {});", st(o)); return true;
    case ZYDIS_MNEMONIC_FCMOVB: return move_if(e, "X86_CC_B");
    case ZYDIS_MNEMONIC_FCMOVE: return move_if(e, "X86_CC_Z");
    case ZYDIS_MNEMONIC_FCMOVBE: return move_if(e, "X86_CC_BE");
    case ZYDIS_MNEMONIC_FCMOVU: return move_if(e, "X86_CC_P");
    case ZYDIS_MNEMONIC_FCMOVNB: return move_if(e, "X86_CC_NB");
    case ZYDIS_MNEMONIC_FCMOVNE: return move_if(e, "X86_CC_NZ");
    case ZYDIS_MNEMONIC_FCMOVNBE: return move_if(e, "X86_CC_NBE");
    case ZYDIS_MNEMONIC_FCMOVNU: return move_if(e, "X86_CC_NP");
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
