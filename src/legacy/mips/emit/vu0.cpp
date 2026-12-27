// Coprocessor 2 of the PlayStation 2: vector unit 0 driven by the Emotion Engine, one instruction at a time (macro mode). Here: moves, loads and stores, the control registers, the integer registers, the unit's data
// memory, its programs, the branches. The vector operations: vu0_vector.cpp.
//
// The registers are in the context, and most of the unit is C++ in the same function. What needs the unit itself goes to the bridge (Host::cop2): starting a program, the waits of the `.i` forms, and the control
// registers behind which something happens. By number:
//   0 to 15   the integer registers, 16 bits                                26  where the last program stopped, read only
//   16 status  only the bits that stay (6 to 11) can be written            27  where vcallmsr starts, in units of 8 bytes, 16 bits
//   17 MAC     read only                                                   28  resets both units: written and read through the bridge
//   18 clip    24 bits                                                     29  which units run: read through the bridge, read only
//   20 R, 21 I, 22 Q                                                       31  writing it starts a program of unit 1: the bridge
// The others are reserved. Read, they give what a console gave (ps2autotests, tests/cpu/vu0_macro/transfer.expected); 30 was never the same twice, and is left to the bridge.
#include "emit/vu0.hpp"

#include <cstdio>

namespace nue::legacy::mips::recomp {

using namespace vu0;

namespace {

std::string general(unsigned n) { return n ? "ctx.r[" + number(n) + "]" : "Reg128{}"; }

// cfc2. The value is 32 bits wide and goes to rt with its sign.
std::string read_control(const std::string& here, unsigned n) {
    switch (n) {
    case 0: case 23: case 25: return "0u";
    case 16: return "ctx.vu_status";
    case 17: return "ctx.vu_mac";
    case 18: return "ctx.vu_clip";
    case 19: return "0x2E30u";
    case 20: return "ctx.vu_r & 0x7FFFFFu";
    case 21: return "ctx.vu_i.u32";
    case 22: return "ctx.vu_q.u32";
    case 24: return "0xC0Cu";
    case 26: return "ctx.vu_tpc";
    case 27: return "ctx.vu_cmsar0";
    default: return n < 16 ? vi(n) : "MIPS_VU0_READ_CONTROL(" + here + ", " + number(n) + ")";
    }
}
void write_control(Unit& u, const std::string& here, unsigned n, const std::string& v) {
    switch (n) {
    case 0: case 17: case 19: case 23: case 24: case 25: case 26: case 29: case 30: return;                              // a constant, read only, or reserved
    case 16: u.line("ctx.vu_status = (ctx.vu_status & 0x3Fu) | (%s & 0xFC0u);", v.c_str()); return;
    case 18: u.line("ctx.vu_clip = %s & 0xFFFFFFu;", v.c_str()); return;
    case 20: u.line("ctx.vu_r = ops::ee_float::random_from(%s);", v.c_str()); return;
    case 21: u.line("ctx.vu_i.u32 = %s;", v.c_str()); return;
    case 22: u.line("ctx.vu_q.u32 = %s;", v.c_str()); return;
    case 27: u.line("ctx.vu_cmsar0 = %s & 0xFFFFu;", v.c_str()); return;
    case 28: case 31: u.line("MIPS_VU0_WRITE_CONTROL(%s, %u, %s);", here.c_str(), n, v.c_str()); return;
    default: u.line("%s = uint16_t(%s);", vi(n).c_str(), v.c_str()); return;
    }
}

bool move(Unit& u, const Instruction& i) {
    const std::string here = u.place(i.address);
    const unsigned rt = i.rt(), rs = i.rs(), other = i.fs();
    if (rs != 0x01 && rs != 0x02 && rs != 0x05 && rs != 0x06) return false;
    if (i.word & 1) u.line("MIPS_VU0_WAIT(%s);", here.c_str());                                                          // the forms with .i wait for the unit's program
    switch (rs) {
    case 0x01: if (rt) u.line("ctx.r[%u] = ops::vu0::to_general(%s);", rt, vf(other).c_str()); break;                    // qmfc2
    case 0x02: u.write32(rt, read_control(here, other)); break;
    case 0x05: if (other) u.line("%s = ops::vu0::to_vector(%s);", vf(other).c_str(), general(rt).c_str()); break;        // qmtc2
    default: write_control(u, here, other, Unit::gpr32(rt)); break;
    }
    return true;
}

// The integer registers: both tables have some. Memory: the unit's own.
bool integer(Unit& u, const Instruction& i) {
    const std::string s = vi(i.fs()), t = vi(i.ft());
    const auto combined = [&](char sign) { if (i.fd() & 15) u.line("%s = uint16_t(%s %c %s);", vi(i.fd()).c_str(), s.c_str(), sign, t.c_str()); return true; };
    const auto memory = [&](const char* name, unsigned first, unsigned second) {
        u.line("ops::vu0::%s<MIPS_MEMORY, %u>(ctx, base, %s, %u, %u);", name, dest(i), u.place(i.address).c_str(), first, second);
        return true;
    };
    const Operation operation(i);
    if (operation.second) {
        switch (operation.index) {
        case 0x34: return memory("lqi", i.ft(), i.fs() & 15);
        case 0x35: return memory("sqi", i.fs(), i.ft() & 15);
        case 0x36: return memory("lqd", i.ft(), i.fs() & 15);
        case 0x37: return memory("sqd", i.fs(), i.ft() & 15);
        case 0x3E: return memory("ilwr", i.ft() & 15, i.fs() & 15);
        case 0x3F: return memory("iswr", i.ft() & 15, i.fs() & 15);
        default: return false;
        }
    }
    switch (operation.index) {
    case 0x30: return combined('+');
    case 0x31: return combined('-');
    case 0x32: if (i.ft() & 15) u.line("%s = uint16_t(%s + %d);", t.c_str(), s.c_str(), int(i.sa() ^ 16) - 16); return true;                         // viaddi: five bits with a sign
    case 0x34: return combined('&');
    case 0x35: return combined('|');
    default: return false;
    }
}

bool start(Unit& u, const Instruction& i) {
    const std::string here = u.place(i.address);
    if (i.function() == 0x38) u.line("MIPS_VU0_START(%s, 0x%Xu);", here.c_str(), unsigned(i.word >> 6 & 0x7FFF) * 8);     // vcallms
    else if (i.function() == 0x39) u.line("MIPS_VU0_START(%s, ctx.vu_cmsar0 * 8u);", here.c_str());                       // vcallmsr
    else return false;
    return true;
}

}  // namespace

bool emit_vu0(Unit& u, const Instruction& i) {
    if (u.profile != Profile::r5900) return false;
    switch (i.op()) {
    case 0x12: return i.rs() >= 16 ? integer(u, i) || start(u, i) || emit_vector(u, i) : move(u, i);
    case 0x36:                                                                                                            // lqc2. A load to register 0 is still made: it may read a device
        if (i.ft()) u.line("%s = ops::vu0::to_vector(%s);", vf(i.ft()).c_str(), u.load(i, 128).c_str());
        else u.line("(void)(%s);", u.load(i, 128).c_str());
        return true;
    case 0x3E: u.line("%s;", u.store(i, 128, "ops::vu0::to_general(" + vf(i.ft()) + ")").c_str()); return true;           // sqc2
    default: return false;
    }
}

// bc2f, bc2t, bc2fl, bc2tl. The condition line of this coprocessor is not one of its flags: it says whether vector unit 1 is running, bit 8 of control register 29.
bool condition_vu0(Unit& u, const Instruction& i, std::string* out) {
    if (u.profile != Profile::r5900 || i.op() != 0x12 || i.rs() != 0x08 || i.rt() > 3) return false;
    *out = "(MIPS_VU0_READ_CONTROL(" + u.place(i.address) + ", 29) & 0x100u) " + (i.rt() & 1 ? "!= 0" : "== 0");
    return true;
}

}  // namespace nue::legacy::mips::recomp
