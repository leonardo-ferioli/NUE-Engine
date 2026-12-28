// Coprocessor 1 of the PSP: singles and words. What an instruction gives is written in ops/fpu.hpp. The recompiler's side: emit/fpu_allegrex.cpp.
#include "frame.hpp"
#include "nue_legacy/mips/ops/fpu.hpp"

namespace nue::legacy::mips::interp {

static bool calculate(Frame<AllegrexContext>& f) {
    const Word w = f.word;
    AllegrexContext& ctx = f.ctx;
    Fpr32& d = ctx.f[w.fd()];
    const float s = ctx.f[w.fs()].f32, t = ctx.f[w.ft()].f32;
    const unsigned function = w.function();
    if (function >= 0x30) {                                                                       // c.<condition>.s
        with<16>(function & 15, [&](auto condition) {
            if (f.before_branch) ops::fpu::compare_before_branch<decltype(condition)::value>(ctx, s, t);
            else ops::fpu::compare<decltype(condition)::value>(ctx, s, t);
        });
        return true;
    }
    switch (function) {
    case 0x00: ops::fpu::put(d, ops::fpu::add(ctx, s, t)); return true;
    case 0x01: ops::fpu::put(d, ops::fpu::subtract(ctx, s, t)); return true;
    case 0x02: ops::fpu::put(d, ops::fpu::multiply(ctx, s, t)); return true;
    case 0x03: ops::fpu::put(d, ops::fpu::divide(ctx, s, t)); return true;
    case 0x04: ops::fpu::put(d, ops::fpu::root(ctx, s)); return true;
    case 0x05: ops::fpu::put(d, ops::fpu::absolute(ctx, s)); return true;
    case 0x06: d.u32 = ctx.f[w.fs()].u32; return true;
    case 0x07: ops::fpu::put(d, ops::fpu::negative(ctx, s)); return true;
    case 0x0D: ops::fpu::put(d, ops::fpu::truncate<int32_t>(ctx, s)); return true;                 // round.w.s, trunc.w.s, ceil.w.s, floor.w.s
    case 0x0C: case 0x0E: case 0x0F: ops::fpu::put(d, ops::fpu::round_to<int32_t>(ctx, s, function & 3)); return true;
    case 0x24: ops::fpu::put(d, ops::fpu::round_to<int32_t>(ctx, s, ctx.fcr31 & 3)); return true;  // cvt.w.s
    default: return false;
    }
}

bool floating(Frame<AllegrexContext>& f) {
    const Word w = f.word;
    AllegrexContext& ctx = f.ctx;
    if (w.op() != 0x11) return false;
    switch (w.rs()) {
    case 0x00: f.write32(w.rt(), ctx.f[w.fs()].u32); return true;                                 // mfc1
    case 0x02: f.write32(w.rt(), ops::fpu::control(ctx, w.fs())); return true;                    // cfc1
    case 0x04: ctx.f[w.fs()].u32 = uint32_t(f.b); return true;                                    // mtc1
    case 0x06: if (w.fs() == 31) ops::fpu::set_control(ctx, uint32_t(f.b)); return true;           // ctc1: only register 31 can be written
    case 0x10: return calculate(f);
    case 0x14:                                                                                    // cvt.s.w
        if (w.function() != 0x20) return false;
        ops::fpu::put(ctx.f[w.fd()], ops::fpu::to_float(ctx.f[w.fs()].s32));
        return true;
    default: return false;                                                                        // the branches: flow.hpp
    }
}

}  // namespace nue::legacy::mips::interp
