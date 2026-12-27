// Coprocessor 1 of the Nintendo 64: singles, doubles, and whole numbers of 32 and 64 bits in 32 registers of 64 bits. What an operation gives is written in ops/fpu.hpp; here is which bits it reads and writes.
//
// Status bit FR says what an odd register number means, and only of an odd one is it asked while the program runs. The rules are those of the chip (ares, ares/n64/cpu/interpreter-fpu.cpp: fgr_s, fgr_t, fgr_d;
// n64-systemtest, src/tests/cop1/full_vs_half_mode.rs), written above paired() in ops/fpu.hpp.
#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

namespace {

enum Format : unsigned { single = 0x10, doubled = 0x11, word = 0x14, longword = 0x15 };                    // the field that says what the source operand is

std::string number_of(unsigned n) { return std::to_string(n); }
std::string whole_register(unsigned n) { return "ctx.f[" + number_of(n) + "]"; }
// The register of 64 bits that a number names where FR matters for the whole of it.
std::string paired(unsigned n) { return n & 1 ? "ctx.f[ops::fpu::paired(ctx, " + number_of(n) + ")]" : whole_register(n); }
// The 32 bits of a register, for the moves and loads.
std::string read_word(unsigned n) { return n & 1 ? "ops::fpu::word(ctx, " + number_of(n) + ")" : whole_register(n) + ".u32"; }
void write_word(Unit& u, unsigned n, const std::string& value) {
    if (n & 1) u.line("ops::fpu::set_word(ctx, %u, %s);", n, value.c_str());
    else u.line("ctx.f[%u].u32 = %s;", n, value.c_str());                                                  // the upper half stays
}

// Operations on a single or a double, by the function field.
bool calculate(Unit& u, const Instruction& i) {
    const bool wide = i.rs() == doubled;
    const std::string member = wide ? ".f64" : ".f32", s = paired(i.fs()) + member, t = whole_register(i.ft()) + member;
    const unsigned function = i.function();
    const auto put = [&](const std::string& value) { u.line("ops::fpu::put(ctx.f[%u], ops::fpu::%s);", i.fd(), value.c_str()); return true; };
    const auto two = [&](const char* name) { return put(std::string(name) + "(ctx, " + s + ", " + t + ")"); };
    const auto one = [&](const char* name) { return put(std::string(name) + "(ctx, " + s + ")"); };
    const auto whole = [&](const char* type, const std::string& mode) { return put("round_to<" + std::string(type) + ">(ctx, " + s + ", " + mode + ")"); };
    if (function >= 0x30) {                                                                                 // c.<condition>.<format>
        u.line("ops::fpu::compare<%u>(ctx, %s, %s);", function & 15, s.c_str(), t.c_str());
        return true;
    }
    if (function >= 0x08 && function <= 0x0F) {                                                             // round, trunc, ceil, floor: in the order of the four modes. .l, then .w
        const char* type = function & 4 ? "int32_t" : "int64_t";
        if ((function & 3) == 1) return put("truncate<" + std::string(type) + ">(ctx, " + s + ")");
        return whole(type, number_of(function & 3));
    }
    switch (function) {
    case 0x00: return two("add");
    case 0x01: return two("subtract");
    case 0x02: return two("multiply");
    case 0x03: return two("divide");
    case 0x04: return one("root");
    case 0x05: return one("absolute");
    case 0x06: u.line("ctx.f[%u].u64 = %s.u64;", i.fd(), paired(i.fs()).c_str()); return true;              // mov.s moves all 64 bits too
    case 0x07: return one("negative");
    case 0x20: return wide && one("narrow");
    case 0x21: return !wide && one("widen");
    case 0x24: return whole("int32_t", "ctx.fcr31 & 3");
    case 0x25: return whole("int64_t", "ctx.fcr31 & 3");
    default: return false;
    }
}

// From whole numbers: cvt.s and cvt.d.
bool from_whole(Unit& u, const Instruction& i) {
    if (i.function() != 0x20 && i.function() != 0x21) return false;
    u.line("ops::fpu::put(ctx.f[%u], ops::fpu::%s(%s.%s));", i.fd(), i.function() == 0x20 ? "to_float" : "to_double", paired(i.fs()).c_str(), i.rs() == longword ? "s64" : "s32");
    return true;
}

}  // namespace

bool emit_fpu_vr4300(Unit& u, const Instruction& i) {
    if (u.profile != Profile::vr4300) return false;
    switch (i.op()) {
    case 0x11: break;
    case 0x31: write_word(u, i.ft(), u.load(i, 32)); return true;                                           // lwc1
    case 0x35: u.line("%s.u64 = %s;", paired(i.ft()).c_str(), u.load(i, 64).c_str()); return true;          // ldc1
    case 0x39: u.line("%s;", u.store(i, 32, read_word(i.ft())).c_str()); return true;                       // swc1
    case 0x3D: u.line("%s;", u.store(i, 64, paired(i.ft()) + ".u64").c_str()); return true;                 // sdc1
    default: return false;
    }
    switch (i.rs()) {
    case 0x00: u.write32(i.rt(), read_word(i.fs())); return true;                                           // mfc1
    case 0x01: u.write64(i.rt(), paired(i.fs()) + ".u64"); return true;                                     // dmfc1
    case 0x02: u.write32(i.rt(), "ops::fpu::control(ctx, " + number_of(i.fs()) + ")"); return true;         // cfc1
    case 0x04: write_word(u, i.fs(), u.read32(i.rt())); return true;                                        // mtc1
    case 0x05: u.line("%s.u64 = %s;", paired(i.fs()).c_str(), Unit::gpr64(i.rt()).c_str()); return true;    // dmtc1
    case 0x06:                                                                                              // ctc1: only register 31 can be written
        if (i.fs() == 31) u.line("ops::fpu::set_control(ctx, %s);", u.read32(i.rt()).c_str());
        return true;
    case single: case doubled: return calculate(u, i);
    case word: case longword: return from_whole(u, i);
    default: return false;                                                                                  // the branches: fpu_condition.cpp
    }
}

}  // namespace nue::legacy::mips::recomp
