#include "recomp/emit_x87.hpp"

// fcom fucom and their pops, ficom, ftst, fxam: C0 to C3 of the status word. fcomi fucomi: the flags.
namespace nue::legacy::x86::tool {
namespace {

bool compare(Emitter& e, const char* helper, unsigned pops) {
    const Insn& i = e.i;
    if (!i.operands()) e.line("{}(ctx, 1);", helper);                                   // fcompp, fucompp
    else if (is_register(i.op[0])) e.line("{}(ctx, {});", helper, st(i.op[i.operands() - 1]));     // Zydis shows st0 before the operand in FUCOMP alone
    else e.line("x87_fcom(ctx, {});", x87_real(e, i.op[0]));
    while (pops--) e.line("x87_pop(ctx);");
    return true;
}
bool compare_integer(Emitter& e, bool pops) {
    e.line("x87_fcom(ctx, {});", x87_integer(e, e.i.op[0]));
    if (pops) e.line("x87_pop(ctx);");
    return true;
}
bool into_flags(Emitter& e, bool quiet, bool pops) {
    e.line("x87_fcomi<0x{:X}u, {}>(ctx, f, {});", e.needed(), quiet, st(e.i.op[1]));
    if (pops) e.line("x87_pop(ctx);");
    return true;
}

}  // namespace

bool emit_x87_compare(Emitter& e) {
    switch (e.i.mnemonic()) {
    case ZYDIS_MNEMONIC_FCOM: return compare(e, "x87_fcom_st", 0);
    case ZYDIS_MNEMONIC_FCOMP: return compare(e, "x87_fcom_st", 1);
    case ZYDIS_MNEMONIC_FCOMPP: return compare(e, "x87_fcom_st", 2);
    case ZYDIS_MNEMONIC_FUCOM: return compare(e, "x87_fucom_st", 0);
    case ZYDIS_MNEMONIC_FUCOMP: return compare(e, "x87_fucom_st", 1);
    case ZYDIS_MNEMONIC_FUCOMPP: return compare(e, "x87_fucom_st", 2);
    case ZYDIS_MNEMONIC_FICOM: return compare_integer(e, false);
    case ZYDIS_MNEMONIC_FICOMP: return compare_integer(e, true);
    case ZYDIS_MNEMONIC_FCOMI: return into_flags(e, false, false);
    case ZYDIS_MNEMONIC_FCOMIP: return into_flags(e, false, true);
    case ZYDIS_MNEMONIC_FUCOMI: return into_flags(e, true, false);
    case ZYDIS_MNEMONIC_FUCOMIP: return into_flags(e, true, true);
    case ZYDIS_MNEMONIC_FTST: e.line("x87_fcom(ctx, 0.0);"); return true;
    case ZYDIS_MNEMONIC_FXAM: e.line("x87_fxam(ctx);"); return true;
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
