// The lower half of a pair as text: a call of vu/operations.hpp for nearly everything. Where a branch goes is written by function.cpp; here it only says whether, or to which address.
#include "emit/text.hpp"

#include <algorithm>

namespace nue::legacy::ps2::vu_recomp {

namespace {

// The name of the function of operations.hpp, where the text is nothing but the call
const char* elementary(Lower op, bool* of_one_lane) {
    *of_one_lane = op >= Lower::esqrt;
    switch (op) {
    case Lower::esadd: return "esadd";
    case Lower::ersadd: return "ersadd";
    case Lower::eleng: return "eleng";
    case Lower::erleng: return "erleng";
    case Lower::eatanxy: return "eatanxy";
    case Lower::eatanxz: return "eatanxz";
    case Lower::esum: return "esum";
    case Lower::esqrt: return "esqrt";
    case Lower::ersqrt: return "ersqrt";
    case Lower::ercpr: return "ercpr";
    case Lower::esin: return "esin";
    case Lower::eatan: return "eatan";
    case Lower::eexp: return "eexp";
    default: return nullptr;
    }
}

const char* condition(Lower op) {
    switch (op) {
    case Lower::ibeq: return "ibeq";
    case Lower::ibne: return "ibne";
    case Lower::ibltz: return "ibltz";
    case Lower::ibgtz: return "ibgtz";
    case Lower::iblez: return "iblez";
    default: return "ibgez";
    }
}

std::string register_of_branch(const Pipeline& state, unsigned n) {
    const int old = state.old_of(n);
    return old < 0 ? "r.vi[" + std::to_string(n) + "]" : "f.old[" + std::to_string(old) + "]";
}

}  // namespace

// Before the upper half, which may add a version to the lists: what the lower half finds in them
void emit_lower_reads(Text& out, const Pair& p) {
    const Pipeline& state = p.node.state;
    if (reads_mac(p.i.lower)) out.line("const uint32_t found = f.mac[%u];", seen(state.mac));
    if (reads_status(p.i.lower)) out.line("const uint32_t found = f.low[%u] | together(f.tally[%u]) | f.division;", seen(state.mac), seen(state.sticky));
    if (reads_clip(p.i.lower)) out.line("const uint32_t found = f.clip[%u];", seen(state.clip));
}

void emit_lower(Text& out, const Pair& p) {
    const Instruction& i = p.i;
    const Lists& after = p.node.live_after;
    const unsigned dest = i.lower_dest, lt = i.lt, ls = i.ls, ld = i.ld, fsf = i.fsf, ftf = i.ftf;
    const int n = int(i.immediate);
    const unsigned constant = unsigned(i.immediate);
    if (i.vi_written && i.vi_late) {
        const Pipeline& state = p.node.state;
        emit_push(out, "old", state.chain_length && state.chain == i.vi_written ? std::min<unsigned>(state.chain_length, kOldValues - 1) : 0, after.of(Lists::old));
        if (after.has(Lists::old, 0)) out.line("f.old[0] = r.vi[%u];", unsigned(i.vi_written));
    }
    switch (i.lower) {
    case Lower::nop: case Lower::waitq: case Lower::waitp: case Lower::unknown: return;
    case Lower::load_i: out.line("r.i.u32 = 0x%08Xu;", unsigned(i.lower_word)); return;
    case Lower::lq: out.line("vu::lq(r, m, %u, %u, %u, %d);", dest, lt, ls, n); return;
    case Lower::sq: out.line("vu::sq(r, m, %u, %u, %u, %d);", dest, ls, lt, n); return;
    case Lower::lqi: out.line("vu::lqi(r, m, %u, %u, %u);", dest, lt, ls); return;
    case Lower::lqd: out.line("vu::lqd(r, m, %u, %u, %u);", dest, lt, ls); return;
    case Lower::sqi: out.line("vu::sqi(r, m, %u, %u, %u);", dest, ls, lt); return;
    case Lower::sqd: out.line("vu::sqd(r, m, %u, %u, %u);", dest, ls, lt); return;
    case Lower::ilw: case Lower::ilwr: out.line("vu::ilw(r, m, %u, %u, %u, %d);", dest, lt, ls, n); return;
    case Lower::isw: case Lower::iswr: out.line("vu::isw(r, m, %u, %u, %u, %d);", dest, lt, ls, n); return;
    case Lower::iaddiu: case Lower::iaddi: out.line("vu::iaddiu(r, %u, %u, %d);", lt, ls, n); return;
    case Lower::isubiu: out.line("vu::isubiu(r, %u, %u, %d);", lt, ls, n); return;
    case Lower::iadd: out.line("vu::iadd(r, %u, %u, %u);", ld, ls, lt); return;
    case Lower::isub: out.line("vu::isub(r, %u, %u, %u);", ld, ls, lt); return;
    case Lower::iand: out.line("vu::iand(r, %u, %u, %u);", ld, ls, lt); return;
    case Lower::ior: out.line("vu::ior(r, %u, %u, %u);", ld, ls, lt); return;

    case Lower::fceq: out.line("vu::fceq(r, found, 0x%Xu);", constant); return;
    case Lower::fcand: out.line("vu::fcand(r, found, 0x%Xu);", constant); return;
    case Lower::fcor: out.line("vu::fcor(r, found, 0x%Xu);", constant); return;
    case Lower::fcget: out.line("vu::fcget(r, %u, found);", lt); return;
    case Lower::fcset:
        if (i.upper == Upper::clip) return;                      // of the two, CLIP stays
        emit_push(out, "clip", seen(p.node.state.clip) + 1, after.of(Lists::clip));
        if (after.has(Lists::clip, 0)) out.line("f.clip[0] = 0x%Xu;", constant);
        return;
    case Lower::fseq: out.line("vu::fseq(r, %u, found, 0x%Xu);", lt, constant); return;
    case Lower::fsand: out.line("vu::fsand(r, %u, found, 0x%Xu);", lt, constant); return;
    case Lower::fsor: out.line("vu::fsor(r, %u, found, 0x%Xu);", lt, constant); return;
    case Lower::fsset:                                           // the divider's bits arrive later: Arrival::sticky
        emit_push(out, "tally", seen(p.node.state.sticky) + 1, after.of(Lists::tally));
        if (after.has(Lists::tally, 0)) out.line("f.tally[0] = apart(0x%Xu);", constant);
        return;
    case Lower::fmeq: out.line("vu::fmeq(r, %u, found, %u);", lt, ls); return;
    case Lower::fmand: out.line("vu::fmand(r, %u, found, %u);", lt, ls); return;
    case Lower::fmor: out.line("vu::fmor(r, %u, found, %u);", lt, ls); return;

    case Lower::b: return;
    case Lower::bal: out.line("vu::set_vi(r, %u, 0x%X);", lt, unsigned(p.on / 8)); return;
    case Lower::jr: out.line("to = uint32_t(r.vi[%u]) * 8 & 0x%X;", ls, unsigned(p.mask)); return;
    case Lower::jalr:
        out.line("to = uint32_t(r.vi[%u]) * 8 & 0x%X;", ls, unsigned(p.mask));
        out.line("vu::set_vi(r, %u, 0x%X);", lt, unsigned(p.on / 8));
        return;
    case Lower::ibeq: case Lower::ibne: case Lower::ibltz: case Lower::ibgtz: case Lower::iblez: case Lower::ibgez:
        out.line("go = vu::branches(vu::Lower::%s, %s, %s);", condition(i.lower), register_of_branch(p.node.state, ls).c_str(), register_of_branch(p.node.state, lt).c_str());
        return;

    case Lower::move: out.line("vu::move(r, %u, %u, %u);", dest, lt, ls); return;
    case Lower::mr32: out.line("vu::mr32(r, %u, %u, %u);", dest, lt, ls); return;
    case Lower::mtir: out.line("vu::mtir(r, %u, %u, %u);", lt, ls, fsf); return;
    case Lower::mfir: out.line("vu::mfir(r, %u, %u, %u);", dest, lt, ls); return;
    case Lower::rnext: out.line("vu::rnext(r, %u, %u);", dest, lt); return;
    case Lower::rget: out.line("vu::rget(r, %u, %u);", dest, lt); return;
    case Lower::rinit: out.line("vu::rinit(r, %u, %u);", ls, fsf); return;
    case Lower::rxor: out.line("vu::rxor(r, %u, %u);", ls, fsf); return;
    case Lower::div: out.line("divide(f, vu::div(r, %u, %u, %u, %u));", ls, fsf, lt, ftf); return;
    case Lower::sqrt: out.line("divide(f, vu::sqrt(r, %u, %u));", lt, ftf); return;
    case Lower::rsqrt: out.line("divide(f, vu::rsqrt(r, %u, %u, %u, %u));", ls, fsf, lt, ftf); return;
    case Lower::xitop: out.line("vu::xitop(r, %u, itop, %u);", lt, p.unit); return;
    case Lower::xtop: out.line("vu::xtop(r, %u, top);", lt); return;
    case Lower::xgkick:
        out.line("f.packet = r.vi[%u] & 0x%X;", ls, unsigned(kDataBytes[p.unit] / 16 - 1));
        out.line("f.kick_begin = std::max(f.t + %u, f.kick_end);", p.elapsed);
        return;
    case Lower::mfp: out.line("vu::mfp(r, %u, %u, r.p.u32);", dest, lt); return;
    case Lower::esadd: case Lower::ersadd: case Lower::eleng: case Lower::erleng: case Lower::eatanxy: case Lower::eatanxz: case Lower::esum:
    case Lower::esqrt: case Lower::ersqrt: case Lower::ercpr: case Lower::esin: case Lower::eatan: case Lower::eexp: {
        bool of_one_lane = false;
        const char* const name = elementary(i.lower, &of_one_lane);
        if (of_one_lane) out.line("f.p_next = vu::%s(r.vf[%u].u32[%u]);", name, ls, fsf);
        else out.line("f.p_next = vu::%s(Vec4(r.vf[%u]));", name, ls);
        return;
    }
    }
}

}  // namespace nue::legacy::ps2::vu_recomp
