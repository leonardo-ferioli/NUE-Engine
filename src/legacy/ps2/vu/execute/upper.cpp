// The upper half: one function for each operation and kind of operand, so that nothing is asked while a program runs.
#include "execute/core.hpp"

namespace nue::legacy::ps2::vu {

namespace {

template <Operand Kind> Vec4 second(Core& c, const Instruction& i) {
    if constexpr (Kind == Operand::vector) return c.r.vf[i.ft];
    else if constexpr (Kind == Operand::lane) return all(c.r.vf[i.ft].u32[i.lane]);
    else if constexpr (Kind == Operand::q) return all(c.time.q());
    else return all(c.r.i.u32);
}

// Flags are left for each lane that is written, also when the result goes to vf0.
template <Upper Op, Operand Kind, bool ToAcc> void sum(Core& c, const Instruction& i) {
    const Vec4& a = c.r.vf[i.fs];
    const Vec4 b = second<Kind>(c, i);
    Sum v;
    if constexpr (Op == Upper::add) v = add(a, b);
    else if constexpr (Op == Upper::sub) v = sub(a, b);
    else if constexpr (Op == Upper::mul) v = mul(a, b);
    else if constexpr (Op == Upper::madd) v = madd(c.r, a, b);
    else if constexpr (Op == Upper::msub) v = msub(c.r, a, b);
    else if constexpr (Op == Upper::opmula) v = opmula(a, b);
    else v = opmsub(c.r, a, b);
    note(c.time.change(), v, i.dest);
    if constexpr (ToAcc) write_acc(c.r, v, i.dest);
    else if (i.fd) write(c.r.vf[i.fd], v, i.dest);
}

template <Upper Op, Operand Kind> void choose(Core& c, const Instruction& i) {
    if (i.fd == 0) return;
    const Vec4 b = second<Kind>(c, i);
    write(c.r.vf[i.fd], Op == Upper::maximum ? maximum(c.r.vf[i.fs], b) : minimum(c.r.vf[i.fs], b), i.dest);
}

template <Vec4 (*Function)(const Vec4&)> void convert(Core& c, const Instruction& i) {
    if (i.fd) write(c.r.vf[i.fd], Function(c.r.vf[i.fs]), i.dest);
}

void clipping(Core& c, const Instruction& i) {
    Flags& f = c.time.change();
    f.clip = clip(f.clip, c.r.vf[i.fs], c.r.vf[i.ft]);
}

template <Upper Op, bool ToAcc> Execute by_operand(Operand kind) {
    switch (kind) {
    case Operand::vector: return sum<Op, Operand::vector, ToAcc>;
    case Operand::lane: return sum<Op, Operand::lane, ToAcc>;
    case Operand::q: return sum<Op, Operand::q, ToAcc>;
    default: return sum<Op, Operand::i, ToAcc>;
    }
}
template <Upper Op> Execute sums(const Instruction& i) { return i.to_acc ? by_operand<Op, true>(i.operand) : by_operand<Op, false>(i.operand); }
template <Upper Op> Execute choices(const Instruction& i) { return i.operand == Operand::vector ? choose<Op, Operand::vector> : i.operand == Operand::lane ? choose<Op, Operand::lane> : choose<Op, Operand::i>; }

}  // namespace

Execute upper_function(const Instruction& i) {
    switch (i.upper) {
    case Upper::add: return sums<Upper::add>(i);
    case Upper::sub: return sums<Upper::sub>(i);
    case Upper::mul: return sums<Upper::mul>(i);
    case Upper::madd: return sums<Upper::madd>(i);
    case Upper::msub: return sums<Upper::msub>(i);
    case Upper::opmula: return sum<Upper::opmula, Operand::vector, true>;
    case Upper::opmsub: return sum<Upper::opmsub, Operand::vector, false>;
    case Upper::maximum: return choices<Upper::maximum>(i);
    case Upper::minimum: return choices<Upper::minimum>(i);
    case Upper::absolute: return convert<absolute>;
    case Upper::to_int: return i.places == 0 ? convert<to_int<0>> : i.places == 4 ? convert<to_int<4>> : i.places == 12 ? convert<to_int<12>> : convert<to_int<15>>;
    case Upper::from_int: return i.places == 0 ? convert<from_int<0>> : i.places == 4 ? convert<from_int<4>> : i.places == 12 ? convert<from_int<12>> : convert<from_int<15>>;
    case Upper::clip: return clipping;
    case Upper::nop: case Upper::unknown: break;
    }
    return nullptr;
}

}  // namespace nue::legacy::ps2::vu
