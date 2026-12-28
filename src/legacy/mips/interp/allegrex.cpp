// The PSP's additions for whole numbers. What they calculate is in ops/allegrex.hpp. The recompiler's side: emit/allegrex.cpp, which also says why halt, mfic and mtic are not here.
#include "frame.hpp"
#include "nue_legacy/mips/ops/allegrex.hpp"

namespace nue::legacy::mips::interp {

bool additions(Frame<AllegrexContext>& f) {
    namespace own = ops::allegrex;
    const Word w = f.word;
    AllegrexContext& ctx = f.ctx;
    const uint32_t s = uint32_t(f.a), t = uint32_t(f.b);
    const unsigned rt = w.rt(), rd = w.rd(), sa = w.sa();
    if (w.op() == 0x00) {
        switch (w.function()) {
        case 0x02: if (w.rs() != 1) return false; f.write32(rd, own::rotr(t, sa)); return true;   // srl with bit 21
        case 0x06: if (sa != 1) return false; f.write32(rd, own::rotr(t, s)); return true;        // srlv with bit 6: rotrv
        case 0x16: f.write32(rd, own::clz(s)); return true;
        case 0x17: f.write32(rd, own::clo(s)); return true;
        case 0x1C: own::madd(ctx.hi, ctx.lo, s, t); return true;
        case 0x1D: own::maddu(ctx.hi, ctx.lo, s, t); return true;
        case 0x2C: f.write32(rd, own::max(s, t)); return true;
        case 0x2D: f.write32(rd, own::min(s, t)); return true;
        case 0x2E: own::msub(ctx.hi, ctx.lo, s, t); return true;
        case 0x2F: own::msubu(ctx.hi, ctx.lo, s, t); return true;
        default: return false;
        }
    }
    if (w.op() != 0x1F) return false;
    switch (w.function()) {
    case 0x00: f.write32(rt, own::ext(s, sa, rd + 1)); return true;                               // rd holds size - 1
    case 0x04: f.write32(rt, own::ins(t, s, sa, rd)); return true;                                // rd holds the last bit
    case 0x20: break;
    default: return false;
    }
    switch (sa) {
    case 0x02: f.write32(rd, own::wsbh(t)); return true;
    case 0x03: f.write32(rd, own::wsbw(t)); return true;
    case 0x10: f.write32(rd, own::seb(t)); return true;
    case 0x14: f.write32(rd, own::bitrev(t)); return true;
    case 0x18: f.write32(rd, own::seh(t)); return true;
    default: return false;
    }
}

}  // namespace nue::legacy::mips::interp
