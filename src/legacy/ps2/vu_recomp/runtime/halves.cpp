// The two halves of a pair (halves.hpp).
#include "runtime/halves.hpp"

namespace nue::legacy::ps2::vu_recomp {

void Leaving::arrive(const Arrivals& arrivals) {
    for (const Arrival& a : arrivals) {
        switch (a.kind) {
        case Arrival::quotient: arrive_q(r, f); break;
        case Arrival::elementary: arrive_p(r, f); break;
        case Arrival::sticky: arrive_sticky(f, a.bits); break;
        }
    }
}

namespace {

Vec4 second(const Leaving& p, const Instruction& i) {
    switch (i.operand) {
    case Operand::vector: return p.r.vf[i.ft];
    case Operand::lane: return vu::all(p.r.vf[i.ft].u32[i.lane]);
    case Operand::q: return vu::all(p.r.q.u32);
    case Operand::i: break;
    }
    return vu::all(p.r.i.u32);
}

Sum sum(const Leaving& p, const Instruction& i) {
    const VuRegisters& r = p.r;
    const Vec4 a = r.vf[i.fs], b = second(p, i);
    switch (i.upper) {
    case Upper::add: return plus(a, b);
    case Upper::sub: return minus(a, b);
    case Upper::madd: return acc_plus(r.acc, r.acc_over, a, b);
    case Upper::msub: return acc_minus(r.acc, r.acc_over, a, b);
    case Upper::opmula: return times(vu::yzx(a), vu::zxy(b));
    case Upper::opmsub: return acc_minus(r.acc, r.acc_over, vu::yzx(a), vu::zxy(b));
    default: return times(a, b);
    }
}

Vec4 converted(const Instruction& i, const Vec4& v) {
    if (i.upper == Upper::absolute) return vu::absolute(v);
    if (i.upper == Upper::to_int) return i.places == 0 ? vu::to_int<0>(v) : i.places == 4 ? vu::to_int<4>(v) : i.places == 12 ? vu::to_int<12>(v) : vu::to_int<15>(v);
    return i.places == 0 ? vu::from_int<0>(v) : i.places == 4 ? vu::from_int<4>(v) : i.places == 12 ? vu::from_int<12>(v) : vu::from_int<15>(v);
}

}  // namespace

void upper_half(Leaving& p, const Instruction& i) {
    VuRegisters& r = p.r;
    Flight& f = p.f;
    if (leaves_flags(i.upper)) {
        const Sum v = sum(p, i);
        const uint32_t mac = vu::mac_of(v, i.dest);
        push(f.mac, mac);
        push(f.low, numbers::summary(mac));
        if (i.lower != Lower::fsset) {                           // which puts its own bits in their place
            push(f.tally, f.tally[0]);
            collect(f.tally[0], v, i.dest);
        }
        if (i.to_acc) vu::write_acc(r, v, i.dest);
        else if (i.fd) vu::write(r.vf[i.fd], v, i.dest);
        return;
    }
    switch (i.upper) {
    case Upper::maximum: if (i.fd) vu::write(r.vf[i.fd], vu::maximum(r.vf[i.fs], second(p, i)), i.dest); return;
    case Upper::minimum: if (i.fd) vu::write(r.vf[i.fd], vu::minimum(r.vf[i.fs], second(p, i)), i.dest); return;
    case Upper::absolute: case Upper::to_int: case Upper::from_int: if (i.fd) vu::write(r.vf[i.fd], converted(i, r.vf[i.fs]), i.dest); return;
    case Upper::clip: push(f.clip, vu::clip(f.clip[0], r.vf[i.fs], r.vf[i.ft])); return;
    default: return;
    }
}

void lower_half(Leaving& p, const Instruction& i) {
    VuRegisters& r = p.r;
    Flight& f = p.f;
    const DataMemory& m = p.memory;
    const Pipeline& state = p.state;
    const unsigned dest = i.lower_dest, lt = i.lt, ls = i.ls, ld = i.ld;
    const uint32_t constant = uint32_t(i.immediate);
    // The lists as they were before the upper half of this pair
    const auto mac = [&] { return f.mac[seen(state.mac) + (leaves_flags(i.upper) ? 1u : 0u)]; };
    const auto status = [&] { return f.low[seen(state.mac) + (leaves_flags(i.upper) ? 1u : 0u)] | together(f.tally[seen(state.sticky) + (leaves_flags(i.upper) ? 1u : 0u)]) | f.division; };
    const auto clip = [&] { return f.clip[seen(state.clip) + (i.upper == Upper::clip ? 1u : 0u)]; };
    const auto branch_sees = [&](unsigned n) { return state.old_of(n) < 0 ? uint32_t(r.vi[n]) : f.old[state.old_of(n)]; };
    if (i.vi_written && i.vi_late) push(f.old, uint32_t(r.vi[i.vi_written]));

    switch (i.lower) {
    case Lower::nop: case Lower::waitq: case Lower::waitp: case Lower::unknown: return;
    case Lower::load_i: r.i.u32 = i.lower_word; return;
    case Lower::lq: vu::lq(r, m, dest, lt, ls, i.immediate); return;
    case Lower::sq: vu::sq(r, m, dest, ls, lt, i.immediate); return;
    case Lower::lqi: vu::lqi(r, m, dest, lt, ls); return;
    case Lower::lqd: vu::lqd(r, m, dest, lt, ls); return;
    case Lower::sqi: vu::sqi(r, m, dest, ls, lt); return;
    case Lower::sqd: vu::sqd(r, m, dest, ls, lt); return;
    case Lower::ilw: case Lower::ilwr: vu::ilw(r, m, dest, lt, ls, i.immediate); return;
    case Lower::isw: case Lower::iswr: vu::isw(r, m, dest, lt, ls, i.immediate); return;
    case Lower::iaddiu: case Lower::iaddi: vu::iaddiu(r, lt, ls, i.immediate); return;
    case Lower::isubiu: vu::isubiu(r, lt, ls, i.immediate); return;
    case Lower::iadd: vu::iadd(r, ld, ls, lt); return;
    case Lower::isub: vu::isub(r, ld, ls, lt); return;
    case Lower::iand: vu::iand(r, ld, ls, lt); return;
    case Lower::ior: vu::ior(r, ld, ls, lt); return;

    case Lower::fceq: vu::fceq(r, clip(), constant); return;
    case Lower::fcand: vu::fcand(r, clip(), constant); return;
    case Lower::fcor: vu::fcor(r, clip(), constant); return;
    case Lower::fcget: vu::fcget(r, lt, clip()); return;
    case Lower::fcset: if (i.upper != Upper::clip) push(f.clip, constant); return;                         // of the two, CLIP stays
    case Lower::fseq: vu::fseq(r, lt, status(), constant); return;
    case Lower::fsand: vu::fsand(r, lt, status(), constant); return;
    case Lower::fsor: vu::fsor(r, lt, status(), constant); return;
    case Lower::fsset: push(f.tally, apart(constant)); return;                                             // the divider's bits: Pipeline::sets
    case Lower::fmeq: vu::fmeq(r, lt, mac(), ls); return;
    case Lower::fmand: vu::fmand(r, lt, mac(), ls); return;
    case Lower::fmor: vu::fmor(r, lt, mac(), ls); return;

    case Lower::b: p.target = vu::branch_target(i, p.at, p.code_mask + 1); return;
    case Lower::bal: {
        const uint32_t back = p.target / 8;
        p.target = vu::branch_target(i, p.at, p.code_mask + 1);
        vu::set_vi(r, lt, back);
        return;
    }
    case Lower::jr: p.target = uint32_t(r.vi[ls]) * 8 & p.code_mask; return;
    case Lower::jalr: {
        const uint32_t back = p.target / 8;
        p.target = uint32_t(r.vi[ls]) * 8 & p.code_mask;
        vu::set_vi(r, lt, back);
        return;
    }
    case Lower::ibeq: case Lower::ibne: case Lower::ibltz: case Lower::ibgtz: case Lower::iblez: case Lower::ibgez:
        if (vu::branches(i.lower, branch_sees(ls), branch_sees(lt))) p.target = vu::branch_target(i, p.at, p.code_mask + 1);
        return;

    case Lower::move: vu::move(r, dest, lt, ls); return;
    case Lower::mr32: vu::mr32(r, dest, lt, ls); return;
    case Lower::mtir: vu::mtir(r, lt, ls, i.fsf); return;
    case Lower::mfir: vu::mfir(r, dest, lt, ls); return;
    case Lower::rnext: vu::rnext(r, dest, lt); return;
    case Lower::rget: vu::rget(r, dest, lt); return;
    case Lower::rinit: vu::rinit(r, ls, i.fsf); return;
    case Lower::rxor: vu::rxor(r, ls, i.fsf); return;
    case Lower::div: divide(f, vu::div(r, ls, i.fsf, lt, i.ftf)); return;
    case Lower::sqrt: divide(f, vu::sqrt(r, lt, i.ftf)); return;
    case Lower::rsqrt: divide(f, vu::rsqrt(r, ls, i.fsf, lt, i.ftf)); return;
    case Lower::xitop: vu::xitop(r, lt, p.itop, p.unit); return;
    case Lower::xtop: vu::xtop(r, lt, p.top); return;
    case Lower::xgkick:
        f.packet = r.vi[ls] & (m.quadwords - 1);
        f.kick_begin = std::max(f.t, f.kick_end);
        return;
    case Lower::mfp: vu::mfp(r, dest, lt, r.p.u32); return;
    case Lower::esadd: case Lower::ersadd: case Lower::eleng: case Lower::erleng: case Lower::eatanxy: case Lower::eatanxz: case Lower::esum:
    case Lower::esqrt: case Lower::ersqrt: case Lower::ercpr: case Lower::esin: case Lower::eatan: case Lower::eexp: f.p_next = vu::elementary(i, r); return;
    }
}

}  // namespace nue::legacy::ps2::vu_recomp
