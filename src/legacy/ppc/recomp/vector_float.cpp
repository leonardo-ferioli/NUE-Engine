// Vector instructions on singles, and VSCR. Owner: package ppc-altivec. The options are those of float.cpp:
//
//   exact_single      on: ppc_exact_v*, which also give the console's NaNs, and 0 for a sum that is denormal before it is rounded
//   fused_madd        on: a * c + b is rounded once, as the console does. exact_single implies it
//   exact_estimates   on: vrefp, vrsqrtefp, vlogefp and vexptefp from the processor's tables; off: the numbers themselves
//   skip_flush_mode   on: the host stays in the mode it is in, whatever VSCR[NJ] says
#include "recomp/vector_text.hpp"

namespace nue::legacy::ppc::tool {
namespace {

// ppc_vquick_maddfp for vmaddfp
std::string quick(const Emitter& e) { return fmt::format("vquick_{}", info(e.i.op).name + 1); }

void multiply_add(Emitter& e) {
    vector_unit(e);
    if (e.options.exact_single) vector_call(e, fmt::format("exact_{}", info(e.i.op).name), "ctx.vscr");
    else if (e.options.fused_madd) vector_call(e);
    else vector_call(e, quick(e));
}
void estimate(Emitter& e) {                                             // the tables work on integers, in any mode, and ask for NJ themselves
    if (e.options.exact_estimates) return vector_call(e, info(e.i.op).name, "ctx.vscr");
    vector_unit(e);
    vector_call(e, quick(e));
}
// With NJ the mode of the host changes now, and nobody can tell from the text which way.
void write_vscr(Emitter& e) {
    e.line("ctx.vscr = {}.u32[0] & (kPpcNonJava | kPpcSat);", e.v(e.i.rb()));
    if (!e.options.skip_flush_mode) e.line("ppc_vectorFlushMode(ctx.fpscr, ctx.vscr);");
}
}  // namespace

bool emit_vector_float(Emitter& e) {
    switch (e.i.op) {
        case Op::vaddfp: case Op::vsubfp:
            vector_unit(e);
            vector_call(e, fmt::format("{}{}", e.options.exact_single ? "exact_" : "", info(e.i.op).name));
            return true;
        case Op::vmaddfp: case Op::vnmsubfp: multiply_add(e); return true;
        case Op::vrefp: case Op::vrsqrtefp: case Op::vlogefp: case Op::vexptefp: estimate(e); return true;

        case Op::vmaxfp: case Op::vminfp: case Op::vrfip: case Op::vrfim: case Op::vcfsx: case Op::vcfux:
            vector_unit(e);
            vector_call(e);
            return true;
        case Op::vcmpeqfp: case Op::vcmpgefp: case Op::vcmpgtfp:
            vector_unit(e);
            vector_compare(e);
            return true;
        case Op::vcmpbfp:
            vector_unit(e);
            vector_compare(e, "ppc_vcr6_bounds");
            return true;
        // These have no use for the mode: a denormal number becomes 0 with its sign either way, and nothing is rounded but as the instruction says.
        case Op::vrfin: case Op::vrfiz: vector_call(e); return true;
        case Op::vctsxs: case Op::vctuxs: vector_saturate(e); return true;

        case Op::mfvscr: e.line("{} = ppc_vscr(ctx.vscr);", e.v(e.i.rd())); return true;
        case Op::mtvscr: write_vscr(e); return true;
        default: return false;
    }
}

}  // namespace nue::legacy::ppc::tool
