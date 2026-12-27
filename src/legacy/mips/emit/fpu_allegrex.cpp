// Coprocessor 1 of the PSP: singles and words in 32 registers of 32 bits. What an operation gives is written in ops/fpu.hpp.
#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

bool compare_before_branch(const Unit& u, uint32_t address);                                                // fpu_condition.cpp

static bool calculate(Unit& u, const Instruction& i) {
    const std::string s = "ctx.f[" + std::to_string(i.fs()) + "].f32", t = "ctx.f[" + std::to_string(i.ft()) + "].f32";
    const unsigned function = i.function();
    const auto put = [&](const std::string& value) { u.line("ops::fpu::put(ctx.f[%u], ops::fpu::%s);", i.fd(), value.c_str()); return true; };
    const auto two = [&](const char* name) { return put(std::string(name) + "(ctx, " + s + ", " + t + ")"); };
    const auto one = [&](const char* name) { return put(std::string(name) + "(ctx, " + s + ")"); };
    const auto whole = [&](const char* mode) { return put("round_to<int32_t>(ctx, " + s + ", " + mode + ")"); };
    if (function >= 0x30) {                                                                                 // c.<condition>.s
        u.line("ops::fpu::compare%s<%u>(ctx, %s, %s);", compare_before_branch(u, i.address) ? "_before_branch" : "", function & 15, s.c_str(), t.c_str());
        return true;
    }
    switch (function) {
    case 0x00: return two("add");
    case 0x01: return two("subtract");
    case 0x02: return two("multiply");
    case 0x03: return two("divide");
    case 0x04: return one("root");
    case 0x05: return one("absolute");
    case 0x06: u.line("ctx.f[%u].u32 = ctx.f[%u].u32;", i.fd(), i.fs()); return true;
    case 0x07: return one("negative");
    case 0x0C: return whole("0");                                                                           // round.w.s, trunc.w.s, ceil.w.s, floor.w.s
    case 0x0D: return one("truncate<int32_t>");
    case 0x0E: return whole("2");
    case 0x0F: return whole("3");
    case 0x24: return whole("ctx.fcr31 & 3");                                                               // cvt.w.s
    default: return false;
    }
}

bool emit_fpu_allegrex(Unit& u, const Instruction& i) {
    if (u.profile != Profile::allegrex) return false;
    switch (i.op()) {
    case 0x11: break;
    case 0x31: u.line("ctx.f[%u].u32 = %s;", i.ft(), u.load(i, 32).c_str()); return true;                   // lwc1
    case 0x39: u.line("%s;", u.store(i, 32, "ctx.f[" + std::to_string(i.ft()) + "].u32").c_str()); return true;       // swc1
    default: return false;
    }
    switch (i.rs()) {
    case 0x00: u.write32(i.rt(), "ctx.f[" + std::to_string(i.fs()) + "].u32"); return true;                 // mfc1
    case 0x02: u.write32(i.rt(), "ops::fpu::control(ctx, " + std::to_string(i.fs()) + ")"); return true;    // cfc1
    case 0x04: u.line("ctx.f[%u].u32 = %s;", i.fs(), u.read32(i.rt()).c_str()); return true;                // mtc1
    case 0x06:                                                                                              // ctc1: only register 31 can be written
        if (i.fs() == 31) u.line("ops::fpu::set_control(ctx, %s);", u.read32(i.rt()).c_str());
        return true;
    case 0x10: return calculate(u, i);
    case 0x14:                                                                                              // cvt.s.w
        if (i.function() != 0x20) return false;
        u.line("ops::fpu::put(ctx.f[%u], ops::fpu::to_float(ctx.f[%u].s32));", i.fd(), i.fs());
        return true;
    default: return false;                                                                                  // the branches: fpu_condition.cpp
    }
}

}  // namespace nue::legacy::mips::recomp
