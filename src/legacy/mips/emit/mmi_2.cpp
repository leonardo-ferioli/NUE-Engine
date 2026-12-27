// MMI2 (function 0x09): signed multiplication and division of words and halfwords, HI and LO whole, shifts by a register, and, exclusive or, lanes to other places.
#include "emit/mmi.hpp"

namespace nue::legacy::mips::recomp::mmi {

bool emit_mmi_2(Unit& u, const Instruction& i) {
    switch (i.id) {
    case NUE_MMI(pmaddw, accumulated);
    case NUE_MMI(pmsubw, accumulated);
    case NUE_MMI(pmultw, accumulated);
    case NUE_MMI(pmaddh, accumulated);
    case NUE_MMI(pmsubh, accumulated);
    case NUE_MMI(pmulth, accumulated);
    case NUE_MMI(phmadh, accumulated);
    case NUE_MMI(phmsbh, accumulated);
    case NUE_MMI(pdivw, accumulated);                            // rd is always 0 in these two: a word with something there is no instruction
    case NUE_MMI(pdivbw, accumulated);
    case NUE_MMI(psllvw, shifted_by);
    case NUE_MMI(psrlvw, shifted_by);
    case RABBITIZER_INSTR_ID_r5900_pmfhi: return result(u, i, "ctx.hi");
    case RABBITIZER_INSTR_ID_r5900_pmflo: return result(u, i, "ctx.lo");
    case NUE_MMI(pinth, two);
    case NUE_MMI(pcpyld, two);
    case NUE_MMI(pand, two);
    case NUE_MMI(pxor, two);
    case NUE_MMI(pexeh, one);
    case NUE_MMI(prevh, one);
    case NUE_MMI(pexew, one);
    case NUE_MMI(prot3w, one);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp::mmi
