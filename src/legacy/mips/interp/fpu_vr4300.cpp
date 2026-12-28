// Coprocessor 1 of the Nintendo 64: which bits an instruction reads and writes. What it gives is written in ops/fpu.hpp. The recompiler's side: emit/fpu_vr4300.cpp.
#include "coprocessors.hpp"

namespace nue::legacy::mips::interp {

namespace {

enum Format : unsigned { single = 0x10, doubled = 0x11, word = 0x14, longword = 0x15 };          // what the source operand is

template <class T> T number_in(const Fpr64& f) {
    if constexpr (std::is_same_v<T, double>) return f.f64;
    else return f.f32;
}
template <class Whole, class T> void to_whole(Vr4300Context& ctx, Fpr64& d, T v, unsigned mode) {
    ops::fpu::put(d, mode == 1 ? ops::fpu::truncate<Whole>(ctx, v) : ops::fpu::round_to<Whole>(ctx, v, mode));
}

// Operations on a single or a double, by the function field
template <class T> bool calculate(Vr4300Context& ctx, Word w) {
    constexpr bool from_double = std::is_same_v<T, double>;
    Fpr64& d = ctx.f[w.fd()];
    const T s = number_in<T>(paired(ctx, w.fs())), t = number_in<T>(ctx.f[w.ft()]);
    const unsigned function = w.function();
    if (function >= 0x30) {                                                                       // c.<condition>.<format>
        with<16>(function & 15, [&](auto condition) { ops::fpu::compare<decltype(condition)::value>(ctx, s, t); });
        return true;
    }
    if (function >= 0x08 && function <= 0x0F) {                                                   // round, trunc, ceil, floor: in the order of the four modes. .l, then .w
        if (function & 4) to_whole<int32_t>(ctx, d, s, function & 3);
        else to_whole<int64_t>(ctx, d, s, function & 3);
        return true;
    }
    switch (function) {
    case 0x00: ops::fpu::put(d, ops::fpu::add(ctx, s, t)); return true;
    case 0x01: ops::fpu::put(d, ops::fpu::subtract(ctx, s, t)); return true;
    case 0x02: ops::fpu::put(d, ops::fpu::multiply(ctx, s, t)); return true;
    case 0x03: ops::fpu::put(d, ops::fpu::divide(ctx, s, t)); return true;
    case 0x04: ops::fpu::put(d, ops::fpu::root(ctx, s)); return true;
    case 0x05: ops::fpu::put(d, ops::fpu::absolute(ctx, s)); return true;
    case 0x06: d.u64 = paired(ctx, w.fs()).u64; return true;                                      // mov.s moves all 64 bits too
    case 0x07: ops::fpu::put(d, ops::fpu::negative(ctx, s)); return true;
    case 0x20:
        if constexpr (from_double) { ops::fpu::put(d, ops::fpu::narrow(ctx, s)); return true; }
        else return false;
    case 0x21:
        if constexpr (!from_double) { ops::fpu::put(d, ops::fpu::widen(ctx, s)); return true; }
        else return false;
    case 0x24: ops::fpu::put(d, ops::fpu::round_to<int32_t>(ctx, s, ctx.fcr31 & 3)); return true;
    case 0x25: ops::fpu::put(d, ops::fpu::round_to<int64_t>(ctx, s, ctx.fcr31 & 3)); return true;
    default: return false;
    }
}

// From whole numbers: cvt.s and cvt.d
bool from_whole(Vr4300Context& ctx, Word w) {
    Fpr64& d = ctx.f[w.fd()];
    const Fpr64 s = paired(ctx, w.fs());
    const bool longs = w.rs() == longword;
    switch (w.function()) {
    case 0x20: ops::fpu::put(d, longs ? ops::fpu::to_float(s.s64) : ops::fpu::to_float(s.s32)); return true;
    case 0x21: ops::fpu::put(d, longs ? ops::fpu::to_double(s.s64) : ops::fpu::to_double(s.s32)); return true;
    default: return false;
    }
}

}  // namespace

bool floating(Frame<Vr4300Context>& f) {
    const Word w = f.word;
    Vr4300Context& ctx = f.ctx;
    if (w.op() != 0x11) return false;
    switch (w.rs()) {
    case 0x00: f.write32(w.rt(), word_of(ctx, w.fs())); return true;                              // mfc1
    case 0x01: f.write64(w.rt(), paired(ctx, w.fs()).u64); return true;                           // dmfc1
    case 0x02: f.write32(w.rt(), ops::fpu::control(ctx, w.fs())); return true;                    // cfc1
    case 0x04: set_word_of(ctx, w.fs(), uint32_t(f.b)); return true;                              // mtc1
    case 0x05: paired(ctx, w.fs()).u64 = f.b; return true;                                        // dmtc1
    case 0x06: if (w.fs() == 31) ops::fpu::set_control(ctx, uint32_t(f.b)); return true;           // ctc1: only register 31 can be written
    case single: return calculate<float>(ctx, w);
    case doubled: return calculate<double>(ctx, w);
    case word: case longword: return from_whole(ctx, w);
    default: return false;                                                                        // the branches: flow.hpp
    }
}

}  // namespace nue::legacy::mips::interp
