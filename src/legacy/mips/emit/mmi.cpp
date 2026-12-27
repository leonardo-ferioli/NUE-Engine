// The Emotion Engine's parallel operations on 128 bits: the shifts by an amount in the instruction and pmfhl, pmthl are here, the four sub-groups in files of their own.
#include "emit/mmi.hpp"

namespace nue::legacy::mips::recomp {

bool emit_mmi(Unit& u, const Instruction& i) {
    using namespace mmi;
    if (u.profile != Profile::r5900) return false;
    // rd from HI and LO, in the arrangement that the name says
    const auto from_pair = [&](const char* name) { return result(u, i, std::string("ops::mmi::") + name + "(ctx.hi, ctx.lo)"); };
    switch (i.id) {
    case NUE_MMI(psllh, shifted);
    case NUE_MMI(psrlh, shifted);
    case NUE_MMI(psrah, shifted);
    case NUE_MMI(psllw, shifted);
    case NUE_MMI(psrlw, shifted);
    case NUE_MMI(psraw, shifted);
    case RABBITIZER_INSTR_ID_r5900_pmfhl_lw: return from_pair("pmfhl_lw");
    case RABBITIZER_INSTR_ID_r5900_pmfhl_uw: return from_pair("pmfhl_uw");
    case RABBITIZER_INSTR_ID_r5900_pmfhl_slw: return from_pair("pmfhl_slw");
    case RABBITIZER_INSTR_ID_r5900_pmfhl_lh: return from_pair("pmfhl_lh");
    case RABBITIZER_INSTR_ID_r5900_pmfhl_sh: return from_pair("pmfhl_sh");
    case RABBITIZER_INSTR_ID_r5900_pmthl_lw: u.line("ops::mmi::pmthl_lw(ctx.hi, ctx.lo, %s);", whole(i.rs()).c_str()); return true;
    default: return emit_mmi_0(u, i) || emit_mmi_1(u, i) || emit_mmi_2(u, i) || emit_mmi_3(u, i);
    }
}

}  // namespace nue::legacy::mips::recomp
