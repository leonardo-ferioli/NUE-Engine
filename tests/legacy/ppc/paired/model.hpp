// What each paired-single instruction does to the registers, written from the definitions: which half of which operand goes where. What is done with the halves is the
// arithmetic of the scalar tests (float/reference.hpp), on integers. What goes beyond the architecture was measured by Andrew Church's test on a Wii U (ppc750cl.s).
#pragma once
#include "float/reference.hpp"
#include "isa/isa.hpp"

namespace nue::legacy::ppc::test {

struct Half { uint64_t bits = 0; Match match = Match::Bits; };

class PairModel {
public:
    // twice: fused_madd = false, where a sum of a product is rounded to double and then to single
    PairModel(Floats& state, bool exact, bool twice = false) : s(state), exact_(exact), twice_(twice) {}
    Match match[2] = {Match::Bits, Match::Bits};                        // how each half is to be compared

    bool run(const tool::Insn& i) {
        using tool::Op;
        const uint64_t a0 = s.f[i.ra()][0], a1 = s.f[i.ra()][1], b0 = s.f[i.rb()][0], b1 = s.f[i.rb()][1], c0 = s.f[i.rc()][0], c1 = s.f[i.rc()][1];
        Half first, second;
        switch (i.op) {
            case Op::ps_add: first = compute(Op::fadds, a0, 0, b0); second = compute(Op::fadds, a1, 0, b1); break;
            case Op::ps_sub: first = compute(Op::fsubs, a0, 0, b0); second = compute(Op::fsubs, a1, 0, b1); break;
            case Op::ps_div: first = compute(Op::fdivs, a0, 0, b0); second = compute(Op::fdivs, a1, 0, b1); break;
            case Op::ps_mul: first = compute(Op::fmuls, a0, c0, 0); second = compute(Op::fmuls, a1, c1, 0); break;
            case Op::ps_muls0: first = compute(Op::fmuls, a0, c0, 0); second = compute(Op::fmuls, a1, c0, 0); break;
            case Op::ps_muls1: first = compute(Op::fmuls, a0, c1, 0); second = compute(Op::fmuls, a1, c1, 0); break;
            case Op::ps_madd: first = compute(Op::fmadds, a0, c0, b0); second = compute(Op::fmadds, a1, c1, b1); break;
            case Op::ps_madds0: first = compute(Op::fmadds, a0, c0, b0); second = compute(Op::fmadds, a1, c0, b1); break;
            case Op::ps_madds1: first = compute(Op::fmadds, a0, c1, b0); second = compute(Op::fmadds, a1, c1, b1); break;
            case Op::ps_msub: first = compute(Op::fmsubs, a0, c0, b0); second = compute(Op::fmsubs, a1, c1, b1); break;
            case Op::ps_nmadd: first = compute(Op::fnmadds, a0, c0, b0); second = compute(Op::fnmadds, a1, c1, b1); break;
            case Op::ps_nmsub: first = compute(Op::fnmsubs, a0, c0, b0); second = compute(Op::fnmsubs, a1, c1, b1); break;
            case Op::ps_sum0: first = compute(Op::fadds, a0, 0, b1); second = {c1}; break;
            case Op::ps_sum1: first = to_first(c0); second = compute(Op::fadds, a0, 0, b1); break;
            case Op::ps_res: first = compute(Op::fres, 0, 0, b0); second = compute(Op::fres, 0, 0, b1); break;
            case Op::ps_rsqrte: first = {church_frsqrte(b0) & ~0x1FFFFFFFull}; second = {church_frsqrte(b1) & ~0x1FFFFFFFull}; break;
            case Op::ps_neg: first = to_first(b0); first.bits ^= kSign; second = {b1 ^ kSign}; break;
            case Op::ps_abs: first = to_first(b0); first.bits &= ~kSign; second = {b1 & ~kSign}; break;
            case Op::ps_nabs: first = to_first(b0); first.bits |= kSign; second = {b1 | kSign}; break;
            case Op::ps_mr: first = to_first(b0); second = {b1}; break;
            case Op::ps_sel: first = to_first(at_least_zero(a0) ? c0 : b0); second = {at_least_zero(a1) ? c1 : b1}; break;
            case Op::ps_merge00: first = to_first(a0); second = to_second(b0); break;
            case Op::ps_merge01: first = to_first(a0); second = {b1}; break;
            case Op::ps_merge10: first = {a1}; second = to_second(b0); break;
            case Op::ps_merge11: first = {a1}; second = {b1}; break;
            case Op::ps_cmpu0: case Op::ps_cmpo0: s.set_field(i.crfd(), soft_compare(a0, b0)); return true;
            case Op::ps_cmpu1: case Op::ps_cmpo1: s.set_field(i.crfd(), soft_compare(a1, b1)); return true;
            default: return false;
        }
        s.f[i.rd()][0] = first.bits;
        s.f[i.rd()][1] = second.bits;
        match[0] = first.match;
        match[1] = second.match;
        if (i.record()) s.set_field(1, s.fpscr >> 28);
        return true;
    }

private:
    static bool at_least_zero(uint64_t d) { return (soft_compare(d, 0) & 6) != 0; }

    // One half through the model of the scalar instruction.
    Half compute(tool::Op op, uint64_t a, uint64_t c, uint64_t b) const {
        using tool::Op;
        const bool sum = op == Op::fmadds || op == Op::fmsubs || op == Op::fnmadds || op == Op::fnmsubs;
        if (sum && twice_) return round_twice(a, c, b, op == Op::fmsubs || op == Op::fnmsubs, op == Op::fnmadds || op == Op::fnmsubs);
        const uint32_t word = sum ? tool::encode(op, {3, 4, 5, 6}) : op == Op::fmuls ? tool::encode(op, {3, 4, 5}) : op == Op::fres ? tool::encode(op, {3, 6}) : tool::encode(op, {3, 4, 6});
        Floats t;
        t.fpscr = s.fpscr;
        t.f[4][0] = a;
        t.f[5][0] = c;
        t.f[6][0] = b;
        FloatModel m(t, false, exact_);
        if (!m.run(tool::decode(word, 0, tool::profile(Cpu::Gekko)))) return {0x7FF4DEADDEADDEADull};         // no result is that one
        Half h{t.f[3][0], m.match};
        if (sum && !exact_ && !(is_single(a) && is_single(b) && is_single(c))) h.match = Match::Nothing;     // paired.h promises it for singles
        return h;
    }
    Half round_twice(uint64_t a, uint64_t c, uint64_t b, bool subtract, bool negate) const {
        Soft wide, narrow;
        wide.mode = narrow.mode = int(s.fpscr & 3);
        narrow.single = true;
        narrow.flush = (s.fpscr & status_bit(kNI)) != 0;
        const uint64_t v = narrow.round(wide.multiply_add(a, c, b, subtract));
        const bool known = is_single(a) && is_single(b) && is_single(c) && !narrow.edge;
        return {negate && !is_nan(v) ? v ^ kSign : v, !known ? Match::Nothing : is_nan(v) ? Match::AnyNaN : Match::Bits};
    }
    // A value that is only moved: kept as it is unless every bit is asked for. Then the first half gets it rounded and the second cut, a single in either case as it is.
    Half to_first(uint64_t d) const {
        if (!exact_ || is_single_bits(d)) return {d};
        if (is_nan(d)) return {d & ~0x1FFFFFFFull};
        Soft r;
        r.single = true;
        r.mode = int(s.fpscr & 3);
        r.flush = (s.fpscr & status_bit(kNI)) != 0;
        return {r.round(d)};
    }
    Half to_second(uint64_t d) const {
        if (!exact_ || is_single_bits(d)) return {d};
        const uint64_t sign = d & kSign, magnitude = d & ~kSign;
        if (is_nan(d)) return {d & ~0x1FFFFFFFull};
        if (magnitude >= 0x47F0000000000000ull) return {sign | 0x47EFFFFFE0000000ull};
        if (magnitude < 0x36A0000000000000ull) return {sign | 0x3810000000000000ull};
        Soft r;
        r.single = true;
        r.mode = 1;
        return {r.round(d)};
    }
    static bool is_single_bits(uint64_t d) { return is_nan(d) ? !(d & 0x1FFFFFFFull) : is_single(d); }

    Floats& s;
    bool exact_, twice_;
};

}  // namespace nue::legacy::ppc::test
