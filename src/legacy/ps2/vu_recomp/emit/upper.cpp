// The upper half of a pair as text: sums with the flags that somebody reads, and what has none.
#include "emit/text.hpp"

namespace nue::legacy::ps2::vu_recomp {

namespace {

std::string number(unsigned n) { return std::to_string(n); }
std::string vf(unsigned n) { return "Vec4(r.vf[" + number(n) + "])"; }             // a copy (code.hpp)

std::string second(const Instruction& i) {
    switch (i.operand) {
    case Operand::vector: return vf(i.ft);
    case Operand::lane: return "vu::all(r.vf[" + number(i.ft) + "].u32[" + number(i.lane) + "])";
    case Operand::q: return "vu::all(r.q.u32)";
    case Operand::i: break;
    }
    return "vu::all(r.i.u32)";
}

std::string sum(const Instruction& i) {
    const std::string a = vf(i.fs), b = second(i);
    switch (i.upper) {
    case Upper::add: return "plus(" + a + ", " + b + ")";
    case Upper::sub: return "minus(" + a + ", " + b + ")";
    case Upper::madd: return "acc_plus(r.acc, r.acc_over, " + a + ", " + b + ")";
    case Upper::msub: return "acc_minus(r.acc, r.acc_over, " + a + ", " + b + ")";
    case Upper::opmula: return "times(vu::yzx(" + a + "), vu::zxy(" + b + "))";
    case Upper::opmsub: return "acc_minus(r.acc, r.acc_over, vu::yzx(" + a + "), vu::zxy(" + b + "))";
    default: return "times(" + a + ", " + b + ")";
    }
}

}  // namespace

void emit_upper(Text& out, const Pair& p) {
    const Instruction& i = p.i;
    const Lists& after = p.node.live_after;
    if (leaves_flags(i.upper)) {
        const unsigned versions = seen(p.node.state.mac) + 1, stays = seen(p.node.state.sticky) + 1;
        const bool mac = after.has(Lists::mac, 0), low = after.has(Lists::low, 0), result = i.dest != 0 && (i.to_acc || i.fd != 0), tally = after.has(Lists::tally, 0) && i.lower != Lower::fsset;
        emit_push(out, "mac", versions, after.of(Lists::mac));
        emit_push(out, "low", versions, after.of(Lists::low));
        if (i.lower != Lower::fsset) emit_push(out, "tally", stays, after.of(Lists::tally));
        if (!result && !mac && !low && !tally) return;
        out.line("const Sum s = %s;", sum(i).c_str());
        if (mac || low) out.line("const uint32_t flags = vu::mac_of(s, %u);", i.dest);
        if (mac) out.line("f.mac[0] = flags;");
        if (low) out.line("f.low[0] = numbers::summary(flags);");
        if (tally) out.line("collect(f.tally[0], s, %u);", i.dest);
        if (result && i.to_acc) out.line("vu::write_acc(r, s, %u);", i.dest);
        else if (result) out.line("vu::write(r.vf[%u], s, %u);", i.fd, i.dest);
        return;
    }
    if (i.upper == Upper::clip) {
        emit_push(out, "clip", seen(p.node.state.clip) + 1, after.of(Lists::clip));
        if (after.has(Lists::clip, 0)) out.line("f.clip[0] = vu::clip(f.clip[0], %s, %s);", vf(i.fs).c_str(), vf(i.ft).c_str());
        return;
    }
    if (i.fd == 0 || i.dest == 0) return;
    std::string v;
    switch (i.upper) {
    case Upper::maximum: v = "vu::maximum(" + vf(i.fs) + ", " + second(i) + ")"; break;
    case Upper::minimum: v = "vu::minimum(" + vf(i.fs) + ", " + second(i) + ")"; break;
    case Upper::absolute: v = "vu::absolute(" + vf(i.fs) + ")"; break;
    case Upper::to_int: v = "vu::to_int<" + number(i.places) + ">(" + vf(i.fs) + ")"; break;
    case Upper::from_int: v = "vu::from_int<" + number(i.places) + ">(" + vf(i.fs) + ")"; break;
    default: return;
    }
    out.line("vu::write(r.vf[%u], %s, %u);", i.fd, v.c_str(), i.dest);
}

}  // namespace nue::legacy::ps2::vu_recomp
