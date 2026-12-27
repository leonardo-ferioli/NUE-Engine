// The multiplier and the divider, hi and lo. The results are functions of ops/integer.hpp: a division by zero has a result on every processor of the family, and not the same one.
// The R5900's three-operand mult and multu, and its second pair of registers, are in r5900.cpp; the Allegrex's multiply and add in allegrex.cpp.
#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

bool emit_muldiv(Unit& u, const Instruction& i) {
    const bool wide = has_64_bits(u.profile), vr4300 = u.profile == Profile::vr4300;
    const unsigned rs = i.rs(), rt = i.rt(), rd = i.rd();
    const auto operation = [&](const char* name) { u.line("ops::integer::%s(ctx.hi, ctx.lo, %s, %s);", name, u.read32(rs).c_str(), u.read32(rt).c_str()); return true; };
    const auto operation64 = [&](const char* name) { u.line("ops::integer::%s(ctx.hi, ctx.lo, %s, %s);", name, Unit::gpr64(rs).c_str(), Unit::gpr64(rt).c_str()); return true; };
    switch (i.id) {
    case RABBITIZER_INSTR_ID_cpu_mult: return u.profile == Profile::r5900 ? false : vr4300 ? operation64("mult_vr4300") : operation("mult");
    case RABBITIZER_INSTR_ID_cpu_multu: return u.profile == Profile::r5900 ? false : operation("multu");
    case RABBITIZER_INSTR_ID_cpu_div: return vr4300 ? operation64("div_vr4300") : operation("div");
    case RABBITIZER_INSTR_ID_cpu_divu: return operation(u.profile == Profile::allegrex ? "divu_allegrex" : "divu");
    case RABBITIZER_INSTR_ID_cpu_dmult: return vr4300 && operation64("dmult");                            // the R5900 has none of the four
    case RABBITIZER_INSTR_ID_cpu_dmultu: return vr4300 && operation64("dmultu");
    case RABBITIZER_INSTR_ID_cpu_ddiv: return vr4300 && operation64("ddiv");
    case RABBITIZER_INSTR_ID_cpu_ddivu: return vr4300 && operation64("ddivu");
    case RABBITIZER_INSTR_ID_cpu_mfhi: if (wide) u.write64(rd, "lo64(ctx.hi)"); else u.write32(rd, "lo32(ctx.hi)"); return true;
    case RABBITIZER_INSTR_ID_cpu_mflo: if (wide) u.write64(rd, "lo64(ctx.lo)"); else u.write32(rd, "lo32(ctx.lo)"); return true;
    case RABBITIZER_INSTR_ID_cpu_mthi: if (wide) u.line("set64(ctx.hi, %s);", Unit::gpr64(rs).c_str()); else u.line("set32(ctx.hi, %s);", u.read32(rs).c_str()); return true;
    case RABBITIZER_INSTR_ID_cpu_mtlo: if (wide) u.line("set64(ctx.lo, %s);", Unit::gpr64(rs).c_str()); else u.line("set32(ctx.lo, %s);", u.read32(rs).c_str()); return true;
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp
