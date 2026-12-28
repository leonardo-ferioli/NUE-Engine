// The instructions of the vector unit that work on singles, pairs, triples and quads: which bits choose one, which sizes it has, how many lanes it reads and writes, and what else is in its word. The recompiler's side:
// emit/vfpu_vector.cpp, whose head has the map of the opcodes.
//
// The unit rounds to the nearest whatever coprocessor 1 is set to: a Nearest is around every instruction, and costs a test. (The recompiler leaves it out of functions that set no mode themselves.)
#include "vector.hpp"

namespace nue::legacy::mips::interp {

namespace {

using namespace unit;

// Operands and results of the present instruction. take() uses up the prefixes that are waiting: once, and after the instruction is known to be one.
class Lane {
public:
    Lane(AllegrexContext& ctx, Word w) : r(w), ctx_(ctx) {}
    const Fields r;

    Lanes s(unsigned n) const { return get_register(ctx_, r.s, n); }
    Lanes t(unsigned n) const { return get_register(ctx_, r.t, n); }
    Lanes d(unsigned n) const { return get_register(ctx_, r.d, n); }
    Prefix take() const { return take_prefix(ctx_); }
    bool put(const Result& result, unsigned n) const { put_register(ctx_, result, r.d, n); return true; }

private:
    AllegrexContext& ctx_;
};

using Two = Result (*)(unsigned n, Lanes s, Lanes t, Prefix p);
using One = Result (*)(unsigned n, Lanes s, Prefix p);

bool two(const Lane& l, uint8_t sizes, Two f) { return has(sizes, l.r.n) && l.put(f(l.r.n, l.s(l.r.n), l.t(l.r.n), l.take()), l.r.n); }
bool one(const Lane& l, uint8_t sizes, One f) { return has(sizes, l.r.n) && l.put(f(l.r.n, l.s(l.r.n), l.take()), l.r.n); }

bool sums(const Lane& l, unsigned which) {
    switch (which) {
    case 0: return two(l, kAll, vadd);
    case 1: return two(l, kAll, vsub);
    case 2: return has(kSingle, l.r.n) && l.put(vsbn(l.s(1), l.t(1), l.take()), 1);
    case 7: return two(l, kAll, vdiv);
    default: return false;
    }
}

bool products(const Lane& l, unsigned which) {
    const unsigned n = l.r.n;
    switch (which) {
    case 0: return two(l, kAll, vmul);
    case 1: return has(kMany, n) && l.put(vdot(l.s(n), l.t(n), l.take()), 1);
    case 2: return has(kMany, n) && l.put(vscl(n, l.s(n), l.t(1), l.r.t >> 5, l.take()), n);     // the row of the single
    case 4: return has(kMany, n) && l.put(vhdp(n, l.s(n), l.t(n), l.take()), 1);
    case 5: return has(kTriple, n) && l.put(vcrs(l.s(3), l.t(3), l.take()), 3);
    case 6: return has(kPair, n) && l.put(vdet(l.s(2), l.t(2), l.take()), 1);
    default: return false;
    }
}

bool comparisons(AllegrexContext& ctx, const Lane& l, Word w) {
    const unsigned n = l.r.n;
    switch (w.bits >> 23 & 7) {
    case 0: vcmp(ctx, n, w.bits & 15, l.s(n), l.t(n), l.take()); return true;
    case 2: return two(l, kAll, vmin);
    case 3: return two(l, kAll, vmax);
    case 5: return two(l, kAll, vscmp);
    case 6: return two(l, kAll, vsge);
    case 7: return two(l, kAll, vslt);
    default: return false;
    }
}

bool conversions(const AllegrexContext& ctx, const Lane& l, Word w) {
    const unsigned n = l.r.n, low = w.bits >> 16 & 31, mode = w.bits >> 21 & 7;
    switch (mode) {
    case 0: case 1: case 2: case 3: return l.put(vf2i(n, mode, low, l.s(n), l.take()), n);        // vf2in, vf2iz, vf2iu, vf2id
    case 4: return l.put(vi2f(n, low, l.s(n), l.take()), n);
    case 5:                                                                                        // vcmovt, vcmovf
        if (w.bits >> 20 & 1) return false;
        return l.put(vcmov(ctx, n, (w.bits >> 19 & 1) == 0, low & 7, l.d(n), l.s(n), l.take()), n);
    default: return false;
    }
}

bool one_operand(AllegrexContext& ctx, const Lane& l, Word w) {
    const unsigned n = l.r.n, group = w.bits >> 19 & 31, which = w.bits >> 16 & 7;
    if (group >= 12 && group < 16) return l.put(vcst(n, w.bits >> 16 & 31, l.take()), n);
    switch (group << 3 | which) {
    case 0 << 3 | 0: return one(l, kAll, vmov);
    case 0 << 3 | 1: return one(l, kAll, vabs);
    case 0 << 3 | 2: return one(l, kAll, vneg);
    case 0 << 3 | 3: return has(kEven, n) && l.put(vidt(n, l.r.d & 3, l.take()), n);
    case 0 << 3 | 4: return one(l, kAll, vsat0);
    case 0 << 3 | 5: return one(l, kAll, vsat1);
    case 0 << 3 | 6: return l.put(vzero(n, l.take()), n);
    case 0 << 3 | 7: return l.put(vone(n, l.take()), n);
    case 2 << 3 | 0: return one(l, kAll, vrcp);
    case 2 << 3 | 1: return one(l, kAll, vrsq);
    case 2 << 3 | 2: return one(l, kAll, vsin);
    case 2 << 3 | 3: return one(l, kAll, vcos);
    case 2 << 3 | 4: return one(l, kAll, vexp2);
    case 2 << 3 | 5: return one(l, kAll, vlog2);
    case 2 << 3 | 6: return one(l, kAll, vsqrt);
    case 2 << 3 | 7: return one(l, kAll, vasin);
    case 3 << 3 | 0: return one(l, kAll, vnrcp);
    case 3 << 3 | 2: return one(l, kAll, vnsin);
    case 3 << 3 | 4: return one(l, kAll, vrexp2);
    case 4 << 3 | 0: if (!has(kSingle, n)) return false; vrnds(ctx, l.s(1), l.take()); return true;
    case 4 << 3 | 1: case 4 << 3 | 2: case 4 << 3 | 3: return l.put(vrnd(ctx, n, which, l.take()), n);        // vrndi, vrndf1, vrndf2
    case 6 << 3 | 2: return has(kEven, n) && l.put(vf2h(n, l.s(n), l.take()), n / 2);
    case 6 << 3 | 3: return has(kSmall, n) && l.put(vh2f(n, l.s(n), l.take()), 2 * n);
    case 6 << 3 | 6: return has(kSingle, n) && l.put(vsbz(l.s(1), l.take()), 1);
    case 6 << 3 | 7: return has(kSingle, n) && l.put(vlgb(l.s(1), l.take()), 1);
    case 7 << 3 | 0: return has(kSingle, n) && l.put(vuc2ifs(l.s(1), l.take()), 4);
    case 7 << 3 | 1: return has(kSingle, n) && l.put(vc2i(l.s(1), l.take()), 4);
    case 7 << 3 | 2: return has(kSmall, n) && l.put(vus2i(n, l.s(n), l.take()), 2 * n);
    case 7 << 3 | 3: return has(kSmall, n) && l.put(vs2i(n, l.s(n), l.take()), 2 * n);
    case 7 << 3 | 4: return has(kQuad, n) && l.put(vi2uc(l.s(4), l.take()), 1);
    case 7 << 3 | 5: return has(kQuad, n) && l.put(vi2c(l.s(4), l.take()), 1);
    case 7 << 3 | 6: return has(kEven, n) && l.put(vi2us(n, l.s(n), l.take()), n / 2);
    case 7 << 3 | 7: return has(kEven, n) && l.put(vi2s(n, l.s(n), l.take()), n / 2);
    case 8 << 3 | 0: return has(kQuad, n) && l.put(vsrt1(l.s(4), l.take()), 4);
    case 8 << 3 | 1: return has(kQuad, n) && l.put(vsrt2(l.s(4), l.take()), 4);
    case 8 << 3 | 2: return one(l, kEven, vbfy1);
    case 8 << 3 | 3: return one(l, kQuad, vbfy2);
    case 8 << 3 | 4: return one(l, kAll, vocp);
    case 8 << 3 | 5: return has(kSmall, n) && l.put(vsocp(n, l.s(n), l.take()), 2 * n);
    case 8 << 3 | 6: return has(kMany, n) && l.put(vfad(l.s(n), l.take()), 1);
    case 8 << 3 | 7: return has(kMany, n) && l.put(vavg(n, l.s(n), l.take()), 1);
    case 9 << 3 | 0: return has(kQuad, n) && l.put(vsrt3(l.s(4), l.take()), 4);
    case 9 << 3 | 1: return has(kQuad, n) && l.put(vsrt4(l.s(4), l.take()), 4);
    case 9 << 3 | 2: return one(l, kAll, vsgn);
    case 11 << 3 | 1: return has(kQuad, n) && l.put(vt4444(l.s(4), l.take()), 2);
    case 11 << 3 | 2: return has(kQuad, n) && l.put(vt5551(l.s(4), l.take()), 2);
    case 11 << 3 | 3: return has(kQuad, n) && l.put(vt5650(l.s(4), l.take()), 2);
    default: return false;
    }
}

}  // namespace

bool vector_lanes(Frame<AllegrexContext>& f) {
    const Word w = f.word;
    AllegrexContext& ctx = f.ctx;
    const Lane l(ctx, w);
    const Nearest nearest(ctx);
    switch (w.op()) {
    case 0x18: return sums(l, w.bits >> 23 & 7);
    case 0x19: return products(l, w.bits >> 23 & 7);
    case 0x1B: return comparisons(ctx, l, w);
    case 0x34:
        switch (w.bits >> 24 & 3) {
        case 0: return one_operand(ctx, l, w);
        case 2: return conversions(ctx, l, w);
        case 3: return has(kSingle, l.r.n) && l.put(vwbn(l.s(1), w.bits >> 16 & 255, l.take()), 1);
        default: return false;
        }
    case 0x37: {                                                                                   // viim.s, vfim.s: the register is where vt is, the number below it
        const unsigned which = w.bits >> 23 & 7;
        if (which < 6) return false;
        put_register(ctx, which == 7 ? vfim(w.imm(), l.take()) : viim(w.simm(), l.take()), l.r.t, 1);
        return true;
    }
    default: return false;
    }
}

}  // namespace nue::legacy::mips::interp
