#include "recomp/emit_x87.hpp"

// fadd fsub fmul fdiv in every form, fsqrt fabs fchs frndint fscale fxtract fprem fprem1.
namespace nue::legacy::x86::tool {
namespace {

// st(d) = st(d) op st(s), or st0 = st0 op memory. `integer`: the FI instructions; `pops`: the P ones, whose destination is st(i).
bool operate(Emitter& e, const char* op, bool integer, bool pops) {
    const Insn& i = e.i;
    if (is_memory(i.op[0])) e.line("x87_op_value<{}>(ctx, {});", op, integer ? x87_integer(e, i.op[0]) : x87_real(e, i.op[0]));
    else e.line("x87_op<{}>(ctx, {}, {});", op, st(i.op[0]), st(i.op[1]));
    if (pops) e.line("x87_pop(ctx);");
    return true;
}
bool alone(Emitter& e, const char* helper) { e.line("{}(ctx);", helper); return true; }

}  // namespace

bool emit_x87_arith(Emitter& e) {
    switch (e.i.mnemonic()) {
    case ZYDIS_MNEMONIC_FADD: return operate(e, "X87_ADD", false, false);
    case ZYDIS_MNEMONIC_FMUL: return operate(e, "X87_MUL", false, false);
    case ZYDIS_MNEMONIC_FSUB: return operate(e, "X87_SUB", false, false);
    case ZYDIS_MNEMONIC_FSUBR: return operate(e, "X87_SUBR", false, false);
    case ZYDIS_MNEMONIC_FDIV: return operate(e, "X87_DIV", false, false);
    case ZYDIS_MNEMONIC_FDIVR: return operate(e, "X87_DIVR", false, false);
    case ZYDIS_MNEMONIC_FADDP: return operate(e, "X87_ADD", false, true);
    case ZYDIS_MNEMONIC_FMULP: return operate(e, "X87_MUL", false, true);
    case ZYDIS_MNEMONIC_FSUBP: return operate(e, "X87_SUB", false, true);
    case ZYDIS_MNEMONIC_FSUBRP: return operate(e, "X87_SUBR", false, true);
    case ZYDIS_MNEMONIC_FDIVP: return operate(e, "X87_DIV", false, true);
    case ZYDIS_MNEMONIC_FDIVRP: return operate(e, "X87_DIVR", false, true);
    case ZYDIS_MNEMONIC_FIADD: return operate(e, "X87_ADD", true, false);
    case ZYDIS_MNEMONIC_FIMUL: return operate(e, "X87_MUL", true, false);
    case ZYDIS_MNEMONIC_FISUB: return operate(e, "X87_SUB", true, false);
    case ZYDIS_MNEMONIC_FISUBR: return operate(e, "X87_SUBR", true, false);
    case ZYDIS_MNEMONIC_FIDIV: return operate(e, "X87_DIV", true, false);
    case ZYDIS_MNEMONIC_FIDIVR: return operate(e, "X87_DIVR", true, false);
    case ZYDIS_MNEMONIC_FSQRT: return alone(e, "x87_fsqrt");
    case ZYDIS_MNEMONIC_FABS: return alone(e, "x87_fabs");
    case ZYDIS_MNEMONIC_FCHS: return alone(e, "x87_fchs");
    case ZYDIS_MNEMONIC_FRNDINT: return alone(e, "x87_frndint");
    case ZYDIS_MNEMONIC_FSCALE: return alone(e, "x87_fscale");
    case ZYDIS_MNEMONIC_FXTRACT: return alone(e, "x87_fxtract");
    case ZYDIS_MNEMONIC_FPREM: return alone(e, "x87_fprem");
    case ZYDIS_MNEMONIC_FPREM1: return alone(e, "x87_fprem1");
    default: return false;
    }
}

}  // namespace nue::legacy::x86::tool
