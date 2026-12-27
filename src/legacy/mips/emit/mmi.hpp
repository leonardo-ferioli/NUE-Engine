// What the files of the parallel operations share (mmi.cpp and mmi_0.cpp to mmi_3.cpp, one for each sub-group of the processor's table): how a call of include/nue_legacy/mips/ops/mmi.hpp is written. A whole
// register is `ctx.r[n]`; $0 is a constant and is never written, so an instruction whose only result goes there leaves no text, and one that also writes HI and LO keeps the call.
#pragma once

#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp::mmi {

inline std::string whole(unsigned n) { return n ? "ctx.r[" + std::to_string(n) + "]" : "Reg128{}"; }

// rd = value
inline bool result(Unit& u, const Instruction& i, const std::string& value) {
    if (i.rd()) u.line("ctx.r[%u] = %s;", i.rd(), value.c_str());
    return true;
}
// rd = f(rs, rt), rd = f(rt)
inline bool two(Unit& u, const Instruction& i, const char* name) { return result(u, i, std::string("ops::mmi::") + name + "(" + whole(i.rs()) + ", " + whole(i.rt()) + ")"); }
inline bool one(Unit& u, const Instruction& i, const char* name) { return result(u, i, std::string("ops::mmi::") + name + "(" + whole(i.rt()) + ")"); }
// rd = f(rt, rs): the shifts by the amounts in rs
inline bool shifted_by(Unit& u, const Instruction& i, const char* name) { return result(u, i, std::string("ops::mmi::") + name + "(" + whole(i.rt()) + ", " + whole(i.rs()) + ")"); }
// rd = f(rt, sa)
inline bool shifted(Unit& u, const Instruction& i, const char* name) { return result(u, i, std::string("ops::mmi::") + name + "(" + whole(i.rt()) + ", " + std::to_string(i.sa()) + ")"); }
// f(HI, LO, rs, rt), with a result for rd or without one
inline bool accumulated(Unit& u, const Instruction& i, const char* name) {
    const std::string call = std::string("ops::mmi::") + name + "(ctx.hi, ctx.lo, " + whole(i.rs()) + ", " + whole(i.rt()) + ")";
    if (i.rd()) return result(u, i, call);
    u.line("%s;", call.c_str());
    return true;
}

// The four sub-groups. False when the instruction is of another one.
bool emit_mmi_0(Unit& unit, const Instruction& i);
bool emit_mmi_1(Unit& unit, const Instruction& i);
bool emit_mmi_2(Unit& unit, const Instruction& i);
bool emit_mmi_3(Unit& unit, const Instruction& i);

}  // namespace nue::legacy::mips::recomp::mmi

// case NUE_MMI(paddw, two)
#define NUE_MMI(name, form) RABBITIZER_INSTR_ID_r5900_##name: return form(u, i, #name)
