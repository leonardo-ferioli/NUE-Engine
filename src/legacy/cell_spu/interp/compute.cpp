// Instructions that compute. The table says which function of ops.h does each and what its arguments are, so the cases write themselves.
#include "interp/interpreter.hpp"
#include "nue/core.h"
#include "nue_legacy/cell_spu/ops.h"

#include <atomic>

namespace nue::legacy::cell_spu::interp {
namespace {
// A scale that no assembler writes, and a number so large that the console's result is not known: ops/float_exact.h. Said once.
[[gnu::noinline, gnu::cold]] void unknown_conversion(const SPURegister& ra, const isa::Insn& n) {
    static std::atomic<bool> said{false};
    if (!spu_conversion_unknown(ra, n.imm, n.op == isa::Op::cfltu) || said.exchange(true)) return;
    NUE_LOGW("cell_spu", "%s: what a console gives here is not known; the nearest integer is used", isa::text(n, 0).c_str());
}
}  // namespace

bool compute(SPUContext& ctx, const isa::Insn& n) {
    using isa::Op;
    SPURegister& t = ctx.r[n.rt];
    const SPURegister &a = ctx.r[n.ra], &b = ctx.r[n.rb], &c = ctx.r[n.rc];
    switch (n.op) {
// Those that leave flags in FPSCR for single precision get it behind their other arguments. In a template, as `fpscr` makes this one, only the branch that is taken has to exist.
#define SPU_RUN_NOTED(op, f, ...) \
    case Op::op: t = [&](auto& fpscr) { if constexpr (isa::notes(Op::op)) return f(__VA_ARGS__, fpscr); else return f(__VA_ARGS__); }(ctx.fpscr); break;
#define SPU_RUN_TAB(op, f) SPU_RUN_NOTED(op, f, a, b)
#define SPU_RUN_TABT(op, f) case Op::op: t = f(a, b, t); break;
#define SPU_RUN_TABC(op, f) SPU_RUN_NOTED(op, f, a, b, c)
#define SPU_RUN_TA(op, f) SPU_RUN_NOTED(op, f, a)
#define SPU_RUN_TAI(op, f) case Op::op: t = f(a, n.imm); break;
#define SPU_RUN_TAO(op, f) SPU_RUN_TAI(op, f)
#define SPU_RUN_TAN(op, f) SPU_RUN_TAI(op, f)
#define SPU_RUN_TAM(op, f) SPU_RUN_TAI(op, f)
#define SPU_RUN_TAF(op, f) SPU_RUN_NOTED(op, f, a, n.imm)
#define SPU_RUN_TAS(op, f) case Op::op: if (n.imm <= 14) [[unlikely]] unknown_conversion(a, n); t = f(a, n.imm); break;
#define SPU_RUN_TI(op, f) case Op::op: t = f(n.imm); break;
#define SPU_RUN_TU(op, f) case Op::op: t = f(uint32_t(n.imm)); break;
#define SPU_RUN_TTU(op, f) case Op::op: t = f(t, uint32_t(n.imm)); break;
#define SPU_RUN_TABX(op, f) case Op::op: t = f(a, b, ctx.fpscr); break;
#define SPU_RUN_TABTX(op, f) case Op::op: t = f(a, b, t, ctx.fpscr); break;
#define SPU_RUN_TAX(op, f) case Op::op: t = f(a, ctx.fpscr); break;
#define SPU_RUN_FR(op, f) case Op::op: t = f(ctx.fpscr); break;
#define SPU_RUN_FW(op, f) case Op::op: f(ctx.fpscr, a); break;
// control() does these
#define SPU_RUN_LD(op, f)
#define SPU_RUN_LX(op, f)
#define SPU_RUN_LA(op, f)
#define SPU_RUN_LR(op, f)
#define SPU_RUN_SD(op, f)
#define SPU_RUN_SX(op, f)
#define SPU_RUN_SA(op, f)
#define SPU_RUN_SR(op, f)
#define SPU_RUN_HAB(op, f)
#define SPU_RUN_HAI(op, f)
#define SPU_RUN_BR(op, f)
#define SPU_RUN_BA(op, f)
#define SPU_RUN_BRL(op, f)
#define SPU_RUN_BAL(op, f)
#define SPU_RUN_BRC(op, f)
#define SPU_RUN_BI(op, f)
#define SPU_RUN_BIL(op, f)
#define SPU_RUN_IR(op, f)
#define SPU_RUN_BIC(op, f)
#define SPU_RUN_HI(op, f)
#define SPU_RUN_HA(op, f)
#define SPU_RUN_HR(op, f)
#define SPU_RUN_ST(op, f)
#define SPU_RUN_STD(op, f)
#define SPU_RUN_NO(op, f)
#define SPU_RUN_MF(op, f)
#define SPU_RUN_MT(op, f)
#define SPU_RUN_CR(op, f)
#define SPU_RUN_CW(op, f)
#define SPU_OP(op, function, name, format, opcode, shape) SPU_RUN_##shape(op, function)
#include "decode/ops.inc"
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::cell_spu::interp
