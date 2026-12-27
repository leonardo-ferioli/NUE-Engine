// Coprocessor 1 of the Emotion Engine: 32 singles that are not IEEE, an accumulator, whole numbers of 32 bits. What an operation gives is written in ops/ee_float.hpp, for bit patterns: a float never appears here.
// The branches on the condition are those of every processor (fpu_condition.cpp).
//
// What the decoder's table has from other processors and this one has not is left alone, and reported: doubles, 64-bit moves, the conversions with a rounding mode of their own, twelve of the sixteen comparisons.
#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

namespace {

std::string bits(unsigned n) { return "ctx.f[" + std::to_string(n) + "].u32"; }

// fmt = single, by the function field
bool calculate(Unit& u, const Instruction& i) {
    const std::string s = bits(i.fs()), t = bits(i.ft());
    const auto one = [&](const char* name, const std::string& v) { u.line("%s = ops::ee_float::%s(ctx.fcr31, %s);", bits(i.fd()).c_str(), name, v.c_str()); return true; };
    const auto two = [&](const char* name) { u.line("%s = ops::ee_float::%s(ctx.fcr31, %s, %s);", bits(i.fd()).c_str(), name, s.c_str(), t.c_str()); return true; };
    // acc and what it remembers, then the operands
    const auto with_acc = [&](const char* name) { u.line("%s = ops::ee_float::%s(ctx.fcr31, ctx.acc.u32, ctx.acc_over, %s, %s);", bits(i.fd()).c_str(), name, s.c_str(), t.c_str()); return true; };
    const auto to_acc = [&](const char* name) { u.line("ctx.acc.u32 = ops::ee_float::%s(ctx.fcr31, ctx.acc_over, %s, %s);", name, s.c_str(), t.c_str()); return true; };
    const auto onto_acc = [&](const char* name) { u.line("ctx.acc.u32 = ops::ee_float::%s(ctx.fcr31, ctx.acc.u32, ctx.acc_over, %s, %s);", name, s.c_str(), t.c_str()); return true; };
    const auto condition = [&](const char* name) { u.line("ops::ee_float::condition(ctx.fcr31, ops::ee_float::%s(%s, %s));", name, s.c_str(), t.c_str()); return true; };
    switch (i.function()) {
    case 0x00: return two("add_s");
    case 0x01: return two("sub_s");
    case 0x02: return two("mul_s");
    case 0x03: return two("div_s");
    case 0x04: return one("sqrt_s", t);                                                                     // the one operand is ft
    case 0x05: return one("abs_s", s);
    case 0x06: u.line("%s = %s;", bits(i.fd()).c_str(), s.c_str()); return true;
    case 0x07: return one("neg_s", s);
    case 0x16: return two("rsqrt_s");
    case 0x18: return to_acc("adda_s");
    case 0x19: return to_acc("suba_s");
    case 0x1A: return to_acc("mula_s");
    case 0x1C: return with_acc("madd_s");
    case 0x1D: return with_acc("msub_s");
    case 0x1E: return onto_acc("madda_s");
    case 0x1F: return onto_acc("msuba_s");
    case 0x24: u.line("%s = ops::ee_float::to_int<0>(%s);", bits(i.fd()).c_str(), s.c_str()); return true;   // cvt.w.s
    case 0x28: return two("max_s");
    case 0x29: return two("min_s");
    case 0x30: u.line("ops::ee_float::condition(ctx.fcr31, false);"); return true;                          // c.f.s
    case 0x32: return condition("equal");
    case 0x34: return condition("less");
    case 0x36: return condition("less_or_equal");
    default: return false;
    }
}

}  // namespace

bool emit_fpu_r5900(Unit& u, const Instruction& i) {
    if (u.profile != Profile::r5900) return false;
    switch (i.op()) {
    case 0x11: break;
    case 0x31: u.line("%s = %s;", bits(i.ft()).c_str(), u.load(i, 32).c_str()); return true;                 // lwc1
    case 0x39: u.line("%s;", u.store(i, 32, bits(i.ft())).c_str()); return true;                             // swc1
    default: return false;
    }
    switch (i.rs()) {
    case 0x00: u.write32(i.rt(), bits(i.fs())); return true;                                                // mfc1
    case 0x02: u.write32(i.rt(), "ops::ee_float::control(ctx.fcr31, " + std::to_string(i.fs()) + ")"); return true;       // cfc1
    case 0x04: u.line("%s = %s;", bits(i.fs()).c_str(), Unit::gpr32(i.rt()).c_str()); return true;           // mtc1
    case 0x06:                                                                                              // ctc1: only register 31 can be written
        if (i.fs() == 31) u.line("ctx.fcr31 = %s & ops::ee_float::kWritable;", Unit::gpr32(i.rt()).c_str());
        return true;
    case 0x10: return calculate(u, i);
    case 0x14:                                                                                              // cvt.s.w
        if (i.function() != 0x20) return false;
        u.line("%s = ops::ee_float::from_int<0>(%s);", bits(i.fd()).c_str(), bits(i.fs()).c_str());
        return true;
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp
