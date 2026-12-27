// MMI3 (function 0x29): unsigned multiplication and division of words, HI and LO whole, the arithmetic shift by a register, or, nor, lanes to other places.
#include "emit/mmi.hpp"

namespace nue::legacy::mips::recomp::mmi {

bool emit_mmi_3(Unit& u, const Instruction& i) {
    switch (i.id) {
    case NUE_MMI(pmadduw, accumulated);
    case NUE_MMI(pmultuw, accumulated);
    case NUE_MMI(pdivuw, accumulated);                           // rd is always 0
    case NUE_MMI(psravw, shifted_by);
    case RABBITIZER_INSTR_ID_r5900_pmthi: u.line("ctx.hi = %s;", whole(i.rs()).c_str()); return true;
    case RABBITIZER_INSTR_ID_r5900_pmtlo: u.line("ctx.lo = %s;", whole(i.rs()).c_str()); return true;
    case NUE_MMI(pinteh, two);
    case NUE_MMI(pcpyud, two);
    // The usual way to copy 128 bits is por with $0
    case RABBITIZER_INSTR_ID_r5900_por: return i.rt() == 0 ? result(u, i, whole(i.rs())) : i.rs() == 0 ? result(u, i, whole(i.rt())) : two(u, i, "por");
    case NUE_MMI(pnor, two);
    case NUE_MMI(pexch, one);
    case NUE_MMI(pcpyh, one);
    case NUE_MMI(pexcw, one);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp::mmi
