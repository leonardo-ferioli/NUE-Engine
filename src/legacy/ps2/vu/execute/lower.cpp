// The lower half: loads and stores, integer registers, flags, branches, the divider, the elementary functions, packets. Most of it is a call of operations.hpp with the fields of the instruction.
#include "execute/core.hpp"

namespace nue::legacy::ps2::vu {

namespace {

// ---------------------------------------------------------------------------------------------------- memory
void f_lq(Core& c, const Instruction& i) { lq(c.r, c.data, i.lower_dest, i.lt, i.ls, i.immediate); }
void f_sq(Core& c, const Instruction& i) { sq(c.r, c.data, i.lower_dest, i.ls, i.lt, i.immediate); }
void f_lqi(Core& c, const Instruction& i) { lqi(c.r, c.data, i.lower_dest, i.lt, i.ls); }
void f_lqd(Core& c, const Instruction& i) { lqd(c.r, c.data, i.lower_dest, i.lt, i.ls); }
void f_sqi(Core& c, const Instruction& i) { sqi(c.r, c.data, i.lower_dest, i.ls, i.lt); }
void f_sqd(Core& c, const Instruction& i) { sqd(c.r, c.data, i.lower_dest, i.ls, i.lt); }
void f_ilw(Core& c, const Instruction& i) { ilw(c.r, c.data, i.lower_dest, i.lt, i.ls, i.immediate); }                  // ILWR, ISWR: the offset is 0
void f_isw(Core& c, const Instruction& i) { isw(c.r, c.data, i.lower_dest, i.lt, i.ls, i.immediate); }

// ---------------------------------------------------------------------------------------------------- integer registers and moves
void f_iaddiu(Core& c, const Instruction& i) { iaddiu(c.r, i.lt, i.ls, i.immediate); }
void f_isubiu(Core& c, const Instruction& i) { isubiu(c.r, i.lt, i.ls, i.immediate); }
void f_iadd(Core& c, const Instruction& i) { iadd(c.r, i.ld, i.ls, i.lt); }
void f_isub(Core& c, const Instruction& i) { isub(c.r, i.ld, i.ls, i.lt); }
void f_iand(Core& c, const Instruction& i) { iand(c.r, i.ld, i.ls, i.lt); }
void f_ior(Core& c, const Instruction& i) { ior(c.r, i.ld, i.ls, i.lt); }
void f_move(Core& c, const Instruction& i) { move(c.r, i.lower_dest, i.lt, i.ls); }
void f_mr32(Core& c, const Instruction& i) { mr32(c.r, i.lower_dest, i.lt, i.ls); }
void f_mtir(Core& c, const Instruction& i) { mtir(c.r, i.lt, i.ls, i.fsf); }
void f_mfir(Core& c, const Instruction& i) { mfir(c.r, i.lower_dest, i.lt, i.ls); }
void f_load_i(Core& c, const Instruction& i) { c.r.i.u32 = i.lower_word; }                                              // after the upper half, which still has the old one

void f_rnext(Core& c, const Instruction& i) { rnext(c.r, i.lower_dest, i.lt); }
void f_rget(Core& c, const Instruction& i) { rget(c.r, i.lower_dest, i.lt); }
void f_rinit(Core& c, const Instruction& i) { rinit(c.r, i.ls, i.fsf); }
void f_rxor(Core& c, const Instruction& i) { rxor(c.r, i.ls, i.fsf); }

// ---------------------------------------------------------------------------------------------------- flags
uint32_t constant(const Instruction& i) { return uint32_t(i.immediate); }
void f_fsand(Core& c, const Instruction& i) { fsand(c.r, i.lt, c.time.status(), constant(i)); }
void f_fsor(Core& c, const Instruction& i) { fsor(c.r, i.lt, c.time.status(), constant(i)); }
void f_fseq(Core& c, const Instruction& i) { fseq(c.r, i.lt, c.time.status(), constant(i)); }
void f_fsset(Core& c, const Instruction& i) { c.time.fsset(constant(i)); }
void f_fmand(Core& c, const Instruction& i) { fmand(c.r, i.lt, c.time.seen().mac, i.ls); }
void f_fmor(Core& c, const Instruction& i) { fmor(c.r, i.lt, c.time.seen().mac, i.ls); }
void f_fmeq(Core& c, const Instruction& i) { fmeq(c.r, i.lt, c.time.seen().mac, i.ls); }
void f_fcand(Core& c, const Instruction& i) { fcand(c.r, c.time.seen().clip, constant(i)); }
void f_fcor(Core& c, const Instruction& i) { fcor(c.r, c.time.seen().clip, constant(i)); }
void f_fceq(Core& c, const Instruction& i) { fceq(c.r, c.time.seen().clip, constant(i)); }
void f_fcget(Core& c, const Instruction& i) { fcget(c.r, i.lt, c.time.seen().clip); }
void f_fcset(Core& c, const Instruction& i) {
    if (i.upper != Upper::clip) c.time.change().clip = constant(i);                                                       // of the two, CLIP stays
}

// ---------------------------------------------------------------------------------------------------- branches
void f_conditional(Core& c, const Instruction& i) {
    if (branches(i.lower, c.time.branch_sees(i.ls), c.time.branch_sees(i.lt))) c.target = branch_target(i, c.at, c.code_bytes);
}
void f_always(Core& c, const Instruction& i) {                                                                           // B, BAL, JR, JALR
    const uint32_t target = is_register_jump(i.lower) ? uint32_t(c.r.vi[i.ls]) * 8 & (c.code_bytes - 1) : branch_target(i, c.at, c.code_bytes);
    if (is_link(i.lower)) set_vi(c.r, i.lt, c.target / 8);                                                               // the instruction after the slot: in a slot, the one after the first at the other branch's target
    c.target = target;
}

// ---------------------------------------------------------------------------------------------------- Q, P, and the console around the unit
void f_div(Core& c, const Instruction& i) { c.time.divide(div(c.r, i.ls, i.fsf, i.lt, i.ftf), i.q_cycles); }
void f_sqrt(Core& c, const Instruction& i) { c.time.divide(sqrt(c.r, i.lt, i.ftf), i.q_cycles); }
void f_rsqrt(Core& c, const Instruction& i) { c.time.divide(rsqrt(c.r, i.ls, i.fsf, i.lt, i.ftf), i.q_cycles); }
void f_elementary(Core& c, const Instruction& i) { c.time.elementary(elementary(i, c.r), i.p_cycles); }
void f_mfp(Core& c, const Instruction& i) { mfp(c.r, i.lower_dest, i.lt, c.time.p()); }
void f_xtop(Core& c, const Instruction& i) { xtop(c.r, i.lt, c.top); }
void f_xitop(Core& c, const Instruction& i) { xitop(c.r, i.lt, c.itop, c.unit); }
void f_xgkick(Core& c, const Instruction& i) {
    c.time.kick();
    c.kick = c.r.vi[i.ls] & (c.data.quadwords - 1);
}

}  // namespace

Execute lower_function(const Instruction& i) {
    switch (i.lower) {
    case Lower::nop: case Lower::waitq: case Lower::waitp: case Lower::unknown: return nullptr;                           // what the two wait for, Timing::issue has done
    case Lower::load_i: return f_load_i;
    case Lower::lq: return f_lq;
    case Lower::sq: return f_sq;
    case Lower::lqi: return f_lqi;
    case Lower::lqd: return f_lqd;
    case Lower::sqi: return f_sqi;
    case Lower::sqd: return f_sqd;
    case Lower::ilw: case Lower::ilwr: return f_ilw;
    case Lower::isw: case Lower::iswr: return f_isw;
    case Lower::iaddiu: case Lower::iaddi: return f_iaddiu;
    case Lower::isubiu: return f_isubiu;
    case Lower::iadd: return f_iadd;
    case Lower::isub: return f_isub;
    case Lower::iand: return f_iand;
    case Lower::ior: return f_ior;
    case Lower::fceq: return f_fceq;
    case Lower::fcset: return f_fcset;
    case Lower::fcand: return f_fcand;
    case Lower::fcor: return f_fcor;
    case Lower::fcget: return f_fcget;
    case Lower::fseq: return f_fseq;
    case Lower::fsset: return f_fsset;
    case Lower::fsand: return f_fsand;
    case Lower::fsor: return f_fsor;
    case Lower::fmeq: return f_fmeq;
    case Lower::fmand: return f_fmand;
    case Lower::fmor: return f_fmor;
    case Lower::b: case Lower::bal: case Lower::jr: case Lower::jalr: return f_always;
    case Lower::ibeq: case Lower::ibne: case Lower::ibltz: case Lower::ibgtz: case Lower::iblez: case Lower::ibgez: return f_conditional;
    case Lower::move: return f_move;
    case Lower::mr32: return f_mr32;
    case Lower::mtir: return f_mtir;
    case Lower::mfir: return f_mfir;
    case Lower::rnext: return f_rnext;
    case Lower::rget: return f_rget;
    case Lower::rinit: return f_rinit;
    case Lower::rxor: return f_rxor;
    case Lower::div: return f_div;
    case Lower::sqrt: return f_sqrt;
    case Lower::rsqrt: return f_rsqrt;
    case Lower::xitop: return f_xitop;
    case Lower::xtop: return f_xtop;
    case Lower::xgkick: return f_xgkick;
    case Lower::mfp: return f_mfp;
    case Lower::esadd: case Lower::ersadd: case Lower::eleng: case Lower::erleng: case Lower::eatanxy: case Lower::eatanxz: case Lower::esum:
    case Lower::esqrt: case Lower::ersqrt: case Lower::ercpr: case Lower::esin: case Lower::eatan: case Lower::eexp: return f_elementary;
    }
    return nullptr;
}

}  // namespace nue::legacy::ps2::vu
