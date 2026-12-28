// The vector operations of coprocessor 2: sums and products with their flags, the divider, conversions, moves between lanes, random numbers. What they give is written in ops/vu0.hpp. The recompiler's side:
// emit/vu0_vector.cpp. Where that one leaves the flags of an operation out because nobody can read them, all of them are worked out here.
#include "frame.hpp"
#include "nue_legacy/mips/ops/vu0.hpp"

namespace nue::legacy::mips::interp {

namespace {

namespace own = ops::vu0;

// The two tables with the same order: the first by the function field, the second, for functions 0x3C to 0x3F, by the sa field and the last two bits. Where the first writes a register, the second writes the accumulator.
struct Operation {
    bool second;
    unsigned index, dest;                                                                         // dest: 8 is lane x, 4 y, 2 z, 1 w
    explicit Operation(Word w) : second(w.function() >= 0x3C), index(second ? w.sa() << 2 | (w.bits & 3) : w.function()), dest(w.bits >> 21 & 15) {}
};

enum class Kind : uint8_t { none, add, sub, mul, madd, msub, cross };

// Sums and products by their index: x to w of ft for every lane below 0x1C, then with Q, with I, with ft itself
Kind kind_of(unsigned index) {
    if (index < 0x10) { constexpr Kind kinds[] = {Kind::add, Kind::sub, Kind::madd, Kind::msub}; return kinds[index >> 2]; }
    if (index < 0x18) return Kind::none;
    if (index < 0x1D || index == 0x1E || index == 0x2A) return Kind::mul;
    switch (index) {
    case 0x20: case 0x22: case 0x28: return Kind::add;
    case 0x21: case 0x23: case 0x29: return Kind::madd;
    case 0x24: case 0x26: case 0x2C: return Kind::sub;
    case 0x25: case 0x27: case 0x2D: return Kind::msub;
    case 0x2E: return Kind::cross;
    default: return Kind::none;
    }
}
Vec4 second_operand(const R5900Context& ctx, Word w, unsigned index) {
    if (index < 0x1C) return own::all(ctx.vf[w.ft()].u32[index & 3]);
    if (index >= 0x28) return ctx.vf[w.ft()];
    const bool q = index < 0x20 ? index == 0x1C : (index & 2) == 0;                               // mulq; then addq maddq addi maddi subq msubq subi msubi
    return own::all(q ? ctx.vu_q.u32 : ctx.vu_i.u32);
}

template <unsigned Dest> own::Sums calculated(R5900Context& ctx, Kind kind, bool to_acc, const Vec4& s, const Vec4& t) {
    switch (kind) {
    case Kind::add: return own::add<Dest, true>(ctx, s, t);
    case Kind::sub: return own::sub<Dest, true>(ctx, s, t);
    case Kind::mul: return own::mul<Dest, true>(ctx, s, t);
    case Kind::madd: return own::madd<Dest, true>(ctx, s, t);
    case Kind::msub: return own::msub<Dest, true>(ctx, s, t);
    default: return to_acc ? own::opmula<Dest, true>(ctx, s, t) : own::opmsub<Dest, true>(ctx, s, t);
    }
}
void sums(R5900Context& ctx, Word w, const Operation& operation, Kind kind) {
    const Vec4 s = ctx.vf[w.fs()], t = second_operand(ctx, w, operation.index);
    with<16>(operation.dest, [&](auto d) {
        constexpr unsigned lanes = decltype(d)::value;
        const own::Sums r = calculated<lanes>(ctx, kind, operation.second, s, t);
        if (operation.second) own::put_acc<lanes>(ctx, r);
        else if (w.fd()) own::put<lanes>(ctx.vf[w.fd()], r);                                      // register 0 stays, and the flags are written all the same
    });
}

// vf[n] = v, in the lanes of the instruction
bool result(R5900Context& ctx, const Operation& operation, unsigned n, const Vec4& v) {
    if (n) with<16>(operation.dest, [&](auto d) { own::put<decltype(d)::value>(ctx.vf[n], v); });
    return true;
}

// The first table's others: maximum and minimum
bool first(R5900Context& ctx, Word w, const Operation& operation) {
    const unsigned index = operation.index;
    const Vec4 s = ctx.vf[w.fs()], t = ctx.vf[w.ft()];
    if (index >= 0x10 && index <= 0x17) {
        const Vec4 one = own::all(t.u32[index & 3]);
        return result(ctx, operation, w.fd(), index < 0x14 ? own::maximum(s, one) : own::minimum(s, one));
    }
    switch (index) {
    case 0x1D: return result(ctx, operation, w.fd(), own::maximum(s, own::all(ctx.vu_i.u32)));
    case 0x1F: return result(ctx, operation, w.fd(), own::minimum(s, own::all(ctx.vu_i.u32)));
    case 0x2B: return result(ctx, operation, w.fd(), own::maximum(s, t));
    case 0x2F: return result(ctx, operation, w.fd(), own::minimum(s, t));
    default: return false;
    }
}

// The second table's others. Results go to ft, or to a register of their own.
bool second(R5900Context& ctx, Word w, const Operation& operation) {
    const unsigned ft = w.ft();
    const Vec4 s = ctx.vf[w.fs()];
    const uint32_t x = s.u32[w.bits >> 21 & 3], y = ctx.vf[ft].u32[w.bits >> 23 & 3];              // of the instructions that take one lane
    const auto put = [&](const Vec4& v) { return result(ctx, operation, ft, v); };
    switch (operation.index) {
    case 0x10: return put(own::from_int<0>(s));                                                   // vitof
    case 0x11: return put(own::from_int<4>(s));
    case 0x12: return put(own::from_int<12>(s));
    case 0x13: return put(own::from_int<15>(s));
    case 0x14: return put(own::to_int<0>(s));                                                     // vftoi
    case 0x15: return put(own::to_int<4>(s));
    case 0x16: return put(own::to_int<12>(s));
    case 0x17: return put(own::to_int<15>(s));
    case 0x1D: return put(own::absolute(s));
    case 0x1F: ctx.vu_clip = ops::ee_float::clip(ctx.vu_clip, s.u32, ctx.vf[ft].u32[3]); return true;       // vclipw
    case 0x2F: return true;                                                                       // vnop
    case 0x30: return put(s);                                                                     // vmove
    case 0x31: return put(own::rotated(s));                                                       // vmr32
    case 0x38: own::div(ctx, x, y); return true;
    case 0x39: own::sqrt(ctx, y); return true;
    case 0x3A: own::rsqrt(ctx, x, y); return true;
    case 0x3B: return true;                                                                       // vwaitq: Q is there
    case 0x3C: if (ft & 15) ctx.vi[ft & 15] = uint16_t(x); return true;                           // vmtir
    case 0x3D: return put(own::all(uint32_t(int32_t(int16_t(ctx.vi[w.fs() & 15])))));              // vmfir
    case 0x40: ctx.vu_r = ops::ee_float::random_next(ctx.vu_r); return put(own::all(ctx.vu_r));    // vrnext
    case 0x41: return put(own::all(ctx.vu_r));                                                    // vrget
    case 0x42: ctx.vu_r = ops::ee_float::random_from(x); return true;                             // vrinit
    case 0x43: ctx.vu_r = ops::ee_float::random_from(ctx.vu_r ^ x); return true;                  // vrxor
    default: return false;
    }
}

}  // namespace

bool vector0_lanes(Frame<R5900Context>& f) {
    const Operation operation(f.word);
    if (const Kind kind = kind_of(operation.index); kind != Kind::none) {
        sums(f.ctx, f.word, operation, kind);
        return true;
    }
    return operation.second ? second(f.ctx, f.word, operation) : first(f.ctx, f.word, operation);
}

}  // namespace nue::legacy::mips::interp
