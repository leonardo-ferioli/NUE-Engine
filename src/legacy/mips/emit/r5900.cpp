// The Emotion Engine's additions for whole numbers outside the parallel ones: 128-bit loads and stores, the multiplier with three operands, the second multiplier and divider with HI1 and LO1, the shift amount
// register, plzcw. What they calculate is in ops/r5900.hpp.
#include "emit/groups.hpp"

#include <cstdio>

namespace nue::legacy::mips::recomp {

namespace {
// rd = low word of the result, which also goes to one of the pairs. The pair is written whether there is an rd or not.
bool multiplied(Unit& u, const Instruction& i, const char* name, unsigned pair) {
    const std::string call = std::string("ops::r5900::") + name + "<" + std::to_string(pair) + ">(ctx.hi, ctx.lo, " + Unit::gpr32(i.rs()) + ", " + Unit::gpr32(i.rt()) + ")";
    if (i.rd()) u.write32(i.rd(), call);
    else u.line("%s;", call.c_str());
    return true;
}
bool divided(Unit& u, const Instruction& i, const char* name) {
    u.line("ops::r5900::%s<1>(ctx.hi, ctx.lo, %s, %s);", name, Unit::gpr32(i.rs()).c_str(), Unit::gpr32(i.rt()).c_str());
    return true;
}
bool shift_amount(Unit& u, const Instruction& i, const char* name, bool immediate) {
    char more[24] = "";
    if (immediate) std::snprintf(more, sizeof more, ", 0x%Xu", unsigned(i.imm()));
    u.line("ctx.sa = ops::r5900::%s(%s%s);", name, Unit::gpr32(i.rs()).c_str(), more);
    return true;
}
}  // namespace

bool emit_r5900(Unit& u, const Instruction& i) {
    if (u.profile != Profile::r5900) return false;
    const unsigned rs = i.rs(), rt = i.rt(), rd = i.rd();
    switch (i.id) {
    // The low four bits of the address are ignored (memory.hpp). A load to $0 is still made: it may read a device.
    case RABBITIZER_INSTR_ID_r5900_lq:
        if (rt) u.line("ctx.r[%u] = %s;", rt, u.load(i, 128).c_str());
        else u.line("(void)(%s);", u.load(i, 128).c_str());
        return true;
    case RABBITIZER_INSTR_ID_r5900_sq: u.line("%s;", u.store(i, 128, rt ? "ctx.r[" + std::to_string(rt) + "]" : "Reg128{}").c_str()); return true;

    case RABBITIZER_INSTR_ID_r5900_mult: return multiplied(u, i, "mult", 0);
    case RABBITIZER_INSTR_ID_cpu_multu: return multiplied(u, i, "multu", 0);
    case RABBITIZER_INSTR_ID_r5900_mult1: return multiplied(u, i, "mult", 1);
    case RABBITIZER_INSTR_ID_r5900_multu1: return multiplied(u, i, "multu", 1);
    case RABBITIZER_INSTR_ID_r5900_madd: return multiplied(u, i, "madd", 0);
    case RABBITIZER_INSTR_ID_r5900_maddu: return multiplied(u, i, "maddu", 0);
    case RABBITIZER_INSTR_ID_r5900_madd1: return multiplied(u, i, "madd", 1);
    case RABBITIZER_INSTR_ID_r5900_maddu1: return multiplied(u, i, "maddu", 1);
    case RABBITIZER_INSTR_ID_r5900_div1: return divided(u, i, "div");
    case RABBITIZER_INSTR_ID_r5900_divu1: return divided(u, i, "divu");
    case RABBITIZER_INSTR_ID_r5900_mfhi1: u.write64(rd, "ctx.hi.u64[1]"); return true;
    case RABBITIZER_INSTR_ID_r5900_mflo1: u.write64(rd, "ctx.lo.u64[1]"); return true;
    case RABBITIZER_INSTR_ID_r5900_mthi1: u.line("ctx.hi.u64[1] = %s;", Unit::gpr64(rs).c_str()); return true;
    case RABBITIZER_INSTR_ID_r5900_mtlo1: u.line("ctx.lo.u64[1] = %s;", Unit::gpr64(rs).c_str()); return true;

    case RABBITIZER_INSTR_ID_r5900_mfsa: u.write64(rd, "ctx.sa"); return true;
    case RABBITIZER_INSTR_ID_r5900_mtsa: return shift_amount(u, i, "mtsa", false);
    case RABBITIZER_INSTR_ID_r5900_mtsab: return shift_amount(u, i, "mtsab", true);
    case RABBITIZER_INSTR_ID_r5900_mtsah: return shift_amount(u, i, "mtsah", true);
    case RABBITIZER_INSTR_ID_r5900_plzcw: u.write64(rd, "ops::r5900::plzcw(" + Unit::gpr64(rs) + ")"); return true;
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp
