// Coprocessor 1 of the Emotion Engine: singles that are not IEEE, for which a register is its bits. What an instruction gives is written in ops/ee_float.hpp. The recompiler's side: emit/fpu_r5900.cpp.
#include "frame.hpp"
#include "nue_legacy/mips/ops/ee_float.hpp"

namespace nue::legacy::mips::interp {

static bool calculate(R5900Context& ctx, Word w) {
    using namespace ops::ee_float;
    uint32_t& d = ctx.f[w.fd()].u32;
    uint32_t& flags = ctx.fcr31;
    const uint32_t s = ctx.f[w.fs()].u32, t = ctx.f[w.ft()].u32, acc = ctx.acc.u32;
    switch (w.function()) {
    case 0x00: d = add_s(flags, s, t); return true;
    case 0x01: d = sub_s(flags, s, t); return true;
    case 0x02: d = mul_s(flags, s, t); return true;
    case 0x03: d = div_s(flags, s, t); return true;
    case 0x04: d = sqrt_s(flags, t); return true;                                                 // the one operand is ft
    case 0x05: d = abs_s(flags, s); return true;
    case 0x06: d = s; return true;
    case 0x07: d = neg_s(flags, s); return true;
    case 0x16: d = rsqrt_s(flags, s, t); return true;
    case 0x18: ctx.acc.u32 = adda_s(flags, ctx.acc_over, s, t); return true;
    case 0x19: ctx.acc.u32 = suba_s(flags, ctx.acc_over, s, t); return true;
    case 0x1A: ctx.acc.u32 = mula_s(flags, ctx.acc_over, s, t); return true;
    case 0x1C: d = madd_s(flags, acc, ctx.acc_over, s, t); return true;
    case 0x1D: d = msub_s(flags, acc, ctx.acc_over, s, t); return true;
    case 0x1E: ctx.acc.u32 = madda_s(flags, acc, ctx.acc_over, s, t); return true;
    case 0x1F: ctx.acc.u32 = msuba_s(flags, acc, ctx.acc_over, s, t); return true;
    case 0x24: d = to_int<0>(s); return true;                                                     // cvt.w.s
    case 0x28: d = max_s(flags, s, t); return true;
    case 0x29: d = min_s(flags, s, t); return true;
    case 0x30: condition(flags, false); return true;                                              // c.f.s
    case 0x32: condition(flags, equal(s, t)); return true;
    case 0x34: condition(flags, less(s, t)); return true;
    case 0x36: condition(flags, less_or_equal(s, t)); return true;
    default: return false;
    }
}

bool floating(Frame<R5900Context>& f) {
    const Word w = f.word;
    R5900Context& ctx = f.ctx;
    if (w.op() != 0x11) return false;
    switch (w.rs()) {
    case 0x00: f.write32(w.rt(), ctx.f[w.fs()].u32); return true;                                 // mfc1
    case 0x02: f.write32(w.rt(), ops::ee_float::control(ctx.fcr31, w.fs())); return true;         // cfc1
    case 0x04: ctx.f[w.fs()].u32 = uint32_t(f.b); return true;                                    // mtc1
    case 0x06: if (w.fs() == 31) ctx.fcr31 = uint32_t(f.b) & ops::ee_float::kWritable; return true;       // ctc1: only register 31 can be written
    case 0x10: return calculate(ctx, w);
    case 0x14:                                                                                    // cvt.s.w
        if (w.function() != 0x20) return false;
        ctx.f[w.fd()].u32 = ops::ee_float::from_int<0>(ctx.f[w.fs()].u32);
        return true;
    default: return false;                                                                        // the branches: flow.hpp
    }
}

}  // namespace nue::legacy::mips::interp
