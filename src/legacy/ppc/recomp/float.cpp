// Scalar floating point: arithmetic, comparisons, estimates. Owner: package ppc-float. Ported from the printers of src/legacy/x360/recomp/recompiler.cpp
// (docs/THIRD_PARTY_PPC.md). float_convert.cpp has the rest, include/nue_legacy/ppc/float.h what the text calls.
//
// Three options choose the text:
//   exact_single      off: the host's own operations, whose results are the console's for every number, as long as single-precision instructions get singles. On:
//                     ppc_exact_*, which also give the console's NaNs and round once whatever the operands are
//   fused_madd        on: a * c + b is rounded once, as the console does; without -mfma an x86-64 port pays for it with a call. exact_single implies it
//   exact_estimates   on: fres and frsqrte from the processor's tables; off: 1 / x and 1 / sqrt(x), which are better and not the same
#include "recomp/float_mode.hpp"

#include <string_view>

namespace nue::legacy::ppc::tool {
namespace {
enum class Mode : uint8_t { Unknown, Scalar, Vector };

// The mode the host is in when the code gets here, as far as the text says: the last switch counts unless something stands after it that others come to or that runs other
// code. Not looking further back than this keeps the time for a long function in bounds, at the price of a test that was not needed.
constexpr size_t kLookBack = 8192;
Mode present_mode(const std::string& text) {
    const std::string_view tail = std::string_view(text).substr(text.size() > kLookBack ? text.size() - kLookBack : 0);
    const size_t at = tail.rfind("FlushMode");
    if (at == std::string_view::npos || at < 7) return Mode::Unknown;
    for (const char* other : {"\nloc_", "PPC_CALL", "PPC_SYSCALL", "PPC_TRAP"}) if (tail.find(other, at) != std::string_view::npos) return Mode::Unknown;
    return tail.substr(at - 7, 7) == "disable" ? Mode::Scalar : Mode::Vector;
}
void set_mode(Emitter& e, Mode wanted) {
    if (!e.cpu.altivec || e.options.skip_flush_mode) return;
    const Mode present = present_mode(e.text);
    if (present != wanted) e.line("ctx.fpscr.{}FlushMode{}();", wanted == Mode::Vector ? "enable" : "disable", present == Mode::Unknown ? "" : "Unconditional");
}

std::string value(const Emitter& e, uint32_t n) { return e.f(n) + ".f64"; }

// a op b. `exact` is what ppc_exact_ has for it.
void two(Emitter& e, const char* op, const char* exact, uint32_t right, bool single) {
    scalar_mode(e);
    const std::string a = value(e, e.i.ra()), b = value(e, right);
    if (e.options.exact_single) float_result(e, fmt::format("ppc_exact_{}{}(ctx, {}, {})", exact, single ? "s" : "", a, b), single);
    else if (single) float_result(e, fmt::format("ppc_single({} {} {})", a, op, b), true);
    else float_result(e, fmt::format("{} {} {}", a, op, b), false);
}

// a * c + b, a * c - b, and both with the sign changed after rounding.
void three(Emitter& e, bool single, bool subtract, bool negate) {
    scalar_mode(e);
    const std::string a = value(e, e.i.ra()), b = value(e, e.i.rb()), c = value(e, e.i.rc());
    if (e.options.exact_single) return float_result(e, fmt::format("ppc_exact_fmadd{}<{}, {}>(ctx, {}, {}, {})", single ? "s" : "", subtract, negate, a, c, b), single);
    std::string sum;
    if (e.options.fused_madd) sum = fmt::format("ppc_fmadd{}({}, {}, {}{})", single ? "s" : "", a, c, subtract ? "-" : "", b);
    else {
        sum = fmt::format("{} * {} {} {}", a, c, subtract ? "-" : "+", b);
        if (single) sum = fmt::format("ppc_single({})", sum);
    }
    float_result(e, negate ? fmt::format("ppc_negate({})", sum) : sum, single);
}

void root(Emitter& e, bool single) {
    scalar_mode(e);
    const std::string b = value(e, e.i.rb());
    if (e.options.exact_single) float_result(e, fmt::format("ppc_exact_fsqrt{}(ctx, {})", single ? "s" : "", b), single);
    else float_result(e, fmt::format(fmt::runtime(single ? "ppc_single(ppc_sqrt({}))" : "ppc_sqrt({})"), b), single);
}

// The tables work on bits, in whatever mode the host is. fres is a single-precision instruction, frsqrte is not.
void estimate(Emitter& e, const char* name, bool single, const char* plain) {
    const std::string b = value(e, e.i.rb());
    if (e.options.exact_estimates) return float_result(e, fmt::format("ppc_{}_{}({})", name, e.cpu.paired ? "750" : "cell", b), single);
    scalar_mode(e);
    float_result(e, fmt::format(fmt::runtime(plain), b), single);
}

void compare(Emitter& e) {                                              // fcmpo differs in the exceptions it reports, and there are none here
    scalar_mode(e);
    e.line("{}.compare({}, {});", e.cr(e.i.crfd()), value(e, e.i.ra()), value(e, e.i.rb()));
}

bool emit_arithmetic(Emitter& e) {
    const Insn& i = e.i;
    switch (i.op) {
        case Op::fadd: two(e, "+", "fadd", i.rb(), false); break;
        case Op::fadds: two(e, "+", "fadd", i.rb(), true); break;
        case Op::fsub: two(e, "-", "fsub", i.rb(), false); break;
        case Op::fsubs: two(e, "-", "fsub", i.rb(), true); break;
        case Op::fmul: two(e, "*", "fmul", i.rc(), false); break;
        case Op::fmuls: two(e, "*", "fmul", i.rc(), true); break;
        case Op::fdiv: two(e, "/", "fdiv", i.rb(), false); break;
        case Op::fdivs: two(e, "/", "fdiv", i.rb(), true); break;
        case Op::fmadd: three(e, false, false, false); break;
        case Op::fmadds: three(e, true, false, false); break;
        case Op::fmsub: three(e, false, true, false); break;
        case Op::fmsubs: three(e, true, true, false); break;
        case Op::fnmadd: three(e, false, false, true); break;
        case Op::fnmadds: three(e, true, false, true); break;
        case Op::fnmsub: three(e, false, true, true); break;
        case Op::fnmsubs: three(e, true, true, true); break;
        case Op::fsqrt: root(e, false); break;
        case Op::fsqrts: root(e, true); break;
        case Op::fres: estimate(e, "fres", true, "ppc_single(1.0 / {})"); break;
        case Op::frsqrte: estimate(e, "frsqrte", false, "1.0 / ppc_sqrt({})"); break;
        case Op::fcmpu: case Op::fcmpo: compare(e); return true;
        default: return false;
    }
    float_record(e);
    return true;
}
}  // namespace

void scalar_mode(Emitter& e) { set_mode(e, Mode::Scalar); }
void vector_mode(Emitter& e) { set_mode(e, Mode::Vector); }

void float_result(Emitter& e, const std::string& text, bool single) {
    if (single && e.cpu.paired) e.line("{0}.ps1 = {0}.f64 = {1};", e.f(e.i.rd()), text);
    else e.line("{}.f64 = {};", e.f(e.i.rd()), text);
}
void float_record(Emitter& e) { if (e.i.record()) e.line("{}.set(ctx.fpscr.bits >> 28);", e.cr(1)); }

bool emit_float(Emitter& e) { return emit_arithmetic(e) || emit_float_convert(e); }

}  // namespace nue::legacy::ppc::tool
