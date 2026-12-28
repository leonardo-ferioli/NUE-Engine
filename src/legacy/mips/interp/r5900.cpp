// The Emotion Engine's additions for whole numbers outside the parallel ones. What they calculate is in ops/r5900.hpp. The recompiler's side: emit/r5900.cpp; lq and sq are in coprocessors.hpp.
#include "frame.hpp"
#include "nue_legacy/mips/ops/r5900.hpp"

namespace nue::legacy::mips::interp {

namespace {

// The multiplications give the low word to rd too, and write their pair whether there is an rd or not.
bool plain(Frame<R5900Context>& f, uint32_t a, uint32_t b) {
    R5900Context& ctx = f.ctx;
    switch (f.word.function()) {
    case 0x18: f.write32(f.word.rd(), ops::r5900::mult<0>(ctx.hi, ctx.lo, a, b)); return true;
    case 0x19: f.write32(f.word.rd(), ops::r5900::multu<0>(ctx.hi, ctx.lo, a, b)); return true;
    case 0x28: f.write64(f.word.rd(), ctx.sa); return true;                                       // mfsa, mtsa
    case 0x29: ctx.sa = ops::r5900::mtsa(a); return true;
    default: return false;
    }
}

bool second_pipeline(Frame<R5900Context>& f, uint32_t a, uint32_t b) {
    R5900Context& ctx = f.ctx;
    const unsigned rd = f.word.rd();
    switch (f.word.function()) {
    case 0x00: f.write32(rd, ops::r5900::madd<0>(ctx.hi, ctx.lo, a, b)); return true;
    case 0x01: f.write32(rd, ops::r5900::maddu<0>(ctx.hi, ctx.lo, a, b)); return true;
    case 0x04: f.write64(rd, ops::r5900::plzcw(f.a)); return true;
    case 0x10: f.write64(rd, ctx.hi.u64[1]); return true;                                         // mfhi1, mthi1, mflo1, mtlo1
    case 0x11: ctx.hi.u64[1] = f.a; return true;
    case 0x12: f.write64(rd, ctx.lo.u64[1]); return true;
    case 0x13: ctx.lo.u64[1] = f.a; return true;
    case 0x18: f.write32(rd, ops::r5900::mult<1>(ctx.hi, ctx.lo, a, b)); return true;
    case 0x19: f.write32(rd, ops::r5900::multu<1>(ctx.hi, ctx.lo, a, b)); return true;
    case 0x1A: ops::r5900::div<1>(ctx.hi, ctx.lo, a, b); return true;
    case 0x1B: ops::r5900::divu<1>(ctx.hi, ctx.lo, a, b); return true;
    case 0x20: f.write32(rd, ops::r5900::madd<1>(ctx.hi, ctx.lo, a, b)); return true;
    case 0x21: f.write32(rd, ops::r5900::maddu<1>(ctx.hi, ctx.lo, a, b)); return true;
    default: return false;
    }
}

}  // namespace

bool emotion(Frame<R5900Context>& f) {
    const uint32_t a = uint32_t(f.a), b = uint32_t(f.b);
    switch (f.word.op()) {
    case 0x00: return plain(f, a, b);
    case 0x01:                                                                                    // mtsab, mtsah
        if (f.word.rt() == 0x18) f.ctx.sa = ops::r5900::mtsab(a, f.word.imm());
        else if (f.word.rt() == 0x19) f.ctx.sa = ops::r5900::mtsah(a, f.word.imm());
        else return false;
        return true;
    case 0x1C: return second_pipeline(f, a, b);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::interp
