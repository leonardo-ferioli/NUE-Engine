// Arithmetic, logic, shifts and comparisons of the general registers, the multiplier and the divider: what emit/integer.cpp and emit/muldiv.cpp write, carried out.
//
// Written once for the four contexts, with operands of 64 bits: a register of 32 bits comes as its sign extension, and sums, logic and comparisons (with and without a sign) of sign extensions have the results of 32 bits.
#pragma once

#include "frame.hpp"
#include "nue_legacy/mips/ops/integer.hpp"

namespace nue::legacy::mips::interp {

// add, addi, sub and their 64-bit forms: the exception, or the result
template <class U, class Context> inline bool checked(Frame<Context>& f, unsigned to, U x, U y, bool subtract) {
    if (subtract ? ops::integer::sub_overflows(x, y) : ops::integer::add_overflows(x, y)) f.ask([&] { f.ctx.host->overflow(f.ctx, f.base, f.pc); });
    else if constexpr (sizeof(U) == 8) f.write64(to, subtract ? x - y : x + y);
    else f.write32(to, subtract ? x - y : x + y);
    return true;
}

template <class Context> inline bool multiplier(Frame<Context>& f) {
    constexpr bool vr4300 = std::is_same_v<Context, Vr4300Context>, r5900 = std::is_same_v<Context, R5900Context>, allegrex = std::is_same_v<Context, AllegrexContext>;
    Context& ctx = f.ctx;
    const uint32_t a = uint32_t(f.a), b = uint32_t(f.b);
    switch (f.word.function()) {
    case 0x10: f.write64(f.word.rd(), lo64(ctx.hi)); return true;
    case 0x11: set64(ctx.hi, f.a); return true;
    case 0x12: f.write64(f.word.rd(), lo64(ctx.lo)); return true;
    case 0x13: set64(ctx.lo, f.a); return true;
    case 0x18:
        if constexpr (r5900) return false;                                                   // three operands: r5900.cpp
        else if constexpr (vr4300) ops::integer::mult_vr4300(ctx.hi, ctx.lo, f.a, f.b);
        else ops::integer::mult(ctx.hi, ctx.lo, a, b);
        return true;
    case 0x19:
        if constexpr (r5900) return false;
        else ops::integer::multu(ctx.hi, ctx.lo, a, b);
        return true;
    case 0x1A:
        if constexpr (vr4300) ops::integer::div_vr4300(ctx.hi, ctx.lo, f.a, f.b);
        else ops::integer::div(ctx.hi, ctx.lo, a, b);
        return true;
    case 0x1B:
        if constexpr (allegrex) ops::integer::divu_allegrex(ctx.hi, ctx.lo, a, b);
        else ops::integer::divu(ctx.hi, ctx.lo, a, b);
        return true;
    default: break;
    }
    if constexpr (vr4300) {
        switch (f.word.function()) {
        case 0x1C: ops::integer::dmult(ctx.hi, ctx.lo, f.a, f.b); return true;
        case 0x1D: ops::integer::dmultu(ctx.hi, ctx.lo, f.a, f.b); return true;
        case 0x1E: ops::integer::ddiv(ctx.hi, ctx.lo, f.a, f.b); return true;
        case 0x1F: ops::integer::ddivu(ctx.hi, ctx.lo, f.a, f.b); return true;
        default: break;
        }
    }
    return false;
}

// Opcode 0: three registers, or two and a number of places
template <class Context> inline bool registers(Frame<Context>& f) {
    constexpr bool allegrex = std::is_same_v<Context, AllegrexContext>;
    const Word w = f.word;
    const unsigned rd = w.rd(), sa = w.sa();
    const uint64_t a = f.a, b = f.b;
    const uint32_t la = uint32_t(a), lb = uint32_t(b);
    int64_t shifted = int32_t(lb);                                                           // what sra moves: the VR4300 all 64 bits, of which the low half is kept
    if constexpr (std::is_same_v<Context, Vr4300Context>) shifted = int64_t(b);
    switch (w.function()) {
    case 0x00: f.write32(rd, lb << sa); return true;
    case 0x02: if (allegrex && w.rs()) return false; f.write32(rd, lb >> sa); return true;    // rotr there
    case 0x03: f.write32(rd, uint32_t(shifted >> sa)); return true;
    case 0x04: f.write32(rd, lb << (la & 31)); return true;
    case 0x06: if (allegrex && sa) return false; f.write32(rd, lb >> (la & 31)); return true;  // rotrv
    case 0x07: f.write32(rd, uint32_t(shifted >> (la & 31))); return true;
    case 0x20: return checked(f, rd, la, lb, false);
    case 0x21: f.write32(rd, la + lb); return true;
    case 0x22: return checked(f, rd, la, lb, true);
    case 0x23: f.write32(rd, la - lb); return true;
    case 0x24: f.write64(rd, a & b); return true;
    case 0x25: f.write64(rd, a | b); return true;
    case 0x26: f.write64(rd, a ^ b); return true;
    case 0x27: f.write64(rd, ~(a | b)); return true;
    case 0x2A: f.write32(rd, int64_t(a) < int64_t(b) ? 1 : 0); return true;
    case 0x2B: f.write32(rd, a < b ? 1 : 0); return true;
    default: break;
    }
    if constexpr (!mips1<Context>) {
        switch (w.function()) {
        case 0x0A: if (b == 0) f.write64(rd, a); return true;                                // movz, movn
        case 0x0B: if (b != 0) f.write64(rd, a); return true;
        default: break;
        }
    }
    if constexpr (wide<Context>) {
        switch (w.function()) {
        case 0x14: f.write64(rd, b << (la & 63)); return true;
        case 0x16: f.write64(rd, b >> (la & 63)); return true;
        case 0x17: f.write64(rd, uint64_t(int64_t(b) >> (la & 63))); return true;
        case 0x2C: return checked(f, rd, a, b, false);
        case 0x2D: f.write64(rd, a + b); return true;
        case 0x2E: return checked(f, rd, a, b, true);
        case 0x2F: f.write64(rd, a - b); return true;
        case 0x38: f.write64(rd, b << sa); return true;
        case 0x3A: f.write64(rd, b >> sa); return true;
        case 0x3B: f.write64(rd, uint64_t(int64_t(b) >> sa)); return true;
        case 0x3C: f.write64(rd, b << (sa + 32)); return true;
        case 0x3E: f.write64(rd, b >> (sa + 32)); return true;
        case 0x3F: f.write64(rd, uint64_t(int64_t(b) >> (sa + 32))); return true;
        default: break;
        }
    }
    return multiplier(f);
}

template <class Context> inline bool integer(Frame<Context>& f) {
    const Word w = f.word;
    const unsigned rt = w.rt();
    const uint64_t a = f.a, number = uint64_t(int64_t(w.simm()));
    switch (w.op()) {
    case 0x00: return registers(f);
    case 0x08: return checked(f, rt, uint32_t(a), uint32_t(number), false);
    case 0x09: f.write32(rt, uint32_t(a) + uint32_t(number)); return true;
    case 0x0A: f.write32(rt, int64_t(a) < int64_t(number) ? 1 : 0); return true;
    case 0x0B: f.write32(rt, a < number ? 1 : 0); return true;                               // the number is sign extended, then compared without a sign
    case 0x0C: f.write64(rt, a & w.imm()); return true;
    case 0x0D: f.write64(rt, a | w.imm()); return true;
    case 0x0E: f.write64(rt, a ^ w.imm()); return true;
    case 0x0F: f.write32(rt, w.imm() << 16); return true;
    default: break;
    }
    if constexpr (wide<Context>) {
        switch (w.op()) {
        case 0x18: return checked(f, rt, a, number, false);
        case 0x19: f.write64(rt, a + number); return true;
        default: break;
        }
    }
    return false;
}

}  // namespace nue::legacy::mips::interp
