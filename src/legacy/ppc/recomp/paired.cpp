// Paired singles, and dcbz_l. Owner: package ppc-paired. What the text calls is in include/nue_legacy/ppc/paired.h; the options are those of float.cpp.
//
// Every instruction writes both halves of its register, so a statement assigns the register as a whole. ps_muls0 and its like take one half of C for both: they are
// written as ps_mul and ps_madd of a pair with that half twice, which on the host is part of the load.
#include "recomp/float_mode.hpp"

namespace nue::legacy::ppc::tool {
namespace {

void result(Emitter& e, const std::string& value) { e.line("{} = {};", e.f(e.i.rd()), value); }

// The factor C: as it is, or its first or second half twice.
enum class Factor : uint8_t { Whole, First, Second };
std::string factor(const Emitter& e, Factor f) {
    const std::string c = e.f(e.i.rc());
    return f == Factor::Whole ? c : fmt::format("ppc_ps_both{}({})", f == Factor::First ? 0 : 1, c);
}

// a op b, half by half.
void two(Emitter& e, const char* op, const std::string& right) {
    const std::string a = e.f(e.i.ra());
    if (e.options.exact_single) result(e, fmt::format("ppc_exact_ps_{}(ctx, {}, {})", op, a, right));
    else result(e, fmt::format("ppc_ps_{}({}, {})", op, a, right));
}
// a * c + b, a * c - b, and both with the sign changed after rounding.
void three(Emitter& e, Factor f, bool subtract, bool negate) {
    const std::string a = e.f(e.i.ra()), c = factor(e, f), b = e.f(e.i.rb());
    if (e.options.exact_single) return result(e, fmt::format("ppc_exact_ps_madd<{}, {}>(ctx, {}, {}, {})", subtract, negate, a, c, b));
    const std::string sum = fmt::format("ppc_ps_{}{}({}, {}, {})", e.options.fused_madd ? "" : "quick_", subtract ? "msub" : "madd", a, c, b);
    result(e, negate ? fmt::format("ppc_ps_negate({})", sum) : sum);
}
// (a0 + b1, c1), (c0, a0 + b1)
void cross_sum(Emitter& e, int half) {
    result(e, fmt::format("{}{}({}{}, {}, {})", e.options.exact_single ? "ppc_exact_ps_sum" : "ppc_ps_sum", half, e.options.exact_single ? "ctx, " : "", e.f(e.i.ra()), e.f(e.i.rc()), e.f(e.i.rb())));
}
void estimate(Emitter& e, const char* name) { result(e, fmt::format("ppc_ps_{}{}({})", e.options.exact_estimates ? "" : "quick_", name, e.f(e.i.rb()))); }

// What moves a pair. The first half may hold more than a single, and the processor rounds it on the way.
std::string moved(const Emitter& e, const std::string& pair) { return e.options.exact_single ? fmt::format("ppc_exact_ps_move(ctx, {})", pair) : pair; }
void sign(Emitter& e, const char* op) { result(e, fmt::format("ppc_ps_{}({})", op, moved(e, e.f(e.i.rb())))); }
void merge(Emitter& e, int first, int second) {
    const bool exact = e.options.exact_single;
    result(e, fmt::format("{}<{}, {}>({}{}, {})", exact ? "ppc_exact_ps_merge" : "ppc_ps_merge", first, second, exact ? "ctx, " : "", e.f(e.i.ra()), e.f(e.i.rb())));
}
void compare(Emitter& e, const char* half) {                            // ps_cmpo differs in the exceptions it reports, and there are none here
    e.line("{}.compare({}.{}, {}.{});", e.cr(e.i.crfd()), e.f(e.i.ra()), half, e.f(e.i.rb()), half);
}

bool emit_no_record(Emitter& e) {
    switch (e.i.op) {
        case Op::ps_cmpu0: case Op::ps_cmpo0: compare(e, "f64"); return true;
        case Op::ps_cmpu1: case Op::ps_cmpo1: compare(e, "ps1"); return true;
        // The locked cache is memory at 0xE0000000. On GameCube and Wii that is above slow_above, and the bridge's hook gets the zeros.
        case Op::dcbz_l: e.line("PPC_ZERO_BLOCK(32, {});", e.indexed()); return true;
        default: return false;
    }
}
}  // namespace

bool emit_paired(Emitter& e) {
    const Insn& i = e.i;
    switch (i.op) {
        case Op::ps_add: two(e, "add", e.f(i.rb())); break;
        case Op::ps_sub: two(e, "sub", e.f(i.rb())); break;
        case Op::ps_div: two(e, "div", e.f(i.rb())); break;
        case Op::ps_mul: two(e, "mul", factor(e, Factor::Whole)); break;
        case Op::ps_muls0: two(e, "mul", factor(e, Factor::First)); break;
        case Op::ps_muls1: two(e, "mul", factor(e, Factor::Second)); break;
        case Op::ps_madd: three(e, Factor::Whole, false, false); break;
        case Op::ps_madds0: three(e, Factor::First, false, false); break;
        case Op::ps_madds1: three(e, Factor::Second, false, false); break;
        case Op::ps_msub: three(e, Factor::Whole, true, false); break;
        case Op::ps_nmadd: three(e, Factor::Whole, false, true); break;
        case Op::ps_nmsub: three(e, Factor::Whole, true, true); break;
        case Op::ps_sum0: cross_sum(e, 0); break;
        case Op::ps_sum1: cross_sum(e, 1); break;
        case Op::ps_res: estimate(e, "res"); break;
        case Op::ps_rsqrte: estimate(e, "rsqrte"); break;
        case Op::ps_neg: sign(e, "neg"); break;
        case Op::ps_abs: sign(e, "abs"); break;
        case Op::ps_nabs: sign(e, "nabs"); break;
        case Op::ps_mr: if (e.options.exact_single || i.rd() != i.rb()) result(e, moved(e, e.f(i.rb()))); break;
        case Op::ps_sel: result(e, moved(e, fmt::format("ppc_ps_sel({}, {}, {})", e.f(i.ra()), e.f(i.rc()), e.f(i.rb())))); break;
        case Op::ps_merge00: merge(e, 0, 0); break;
        case Op::ps_merge01: merge(e, 0, 1); break;
        case Op::ps_merge10: merge(e, 1, 0); break;
        case Op::ps_merge11: merge(e, 1, 1); break;
        default: return emit_no_record(e);
    }
    float_record(e);
    return true;
}

}  // namespace nue::legacy::ppc::tool
