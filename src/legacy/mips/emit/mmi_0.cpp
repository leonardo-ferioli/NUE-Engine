// MMI0 (function 0x08): add and subtract, wrapping and kept inside the signed numbers, greater than, maximum, interleave the lower halves, pack, colours.
#include "emit/mmi.hpp"

namespace nue::legacy::mips::recomp::mmi {

bool emit_mmi_0(Unit& u, const Instruction& i) {
    switch (i.id) {
    case NUE_MMI(paddw, two);
    case NUE_MMI(psubw, two);
    case NUE_MMI(pcgtw, two);
    case NUE_MMI(pmaxw, two);
    case NUE_MMI(paddh, two);
    case NUE_MMI(psubh, two);
    case NUE_MMI(pcgth, two);
    case NUE_MMI(pmaxh, two);
    case NUE_MMI(paddb, two);
    case NUE_MMI(psubb, two);
    case NUE_MMI(pcgtb, two);
    case NUE_MMI(paddsw, two);
    case NUE_MMI(psubsw, two);
    case NUE_MMI(pextlw, two);
    case NUE_MMI(ppacw, two);
    case NUE_MMI(paddsh, two);
    case NUE_MMI(psubsh, two);
    case NUE_MMI(pextlh, two);
    case NUE_MMI(ppach, two);
    case NUE_MMI(paddsb, two);
    case NUE_MMI(psubsb, two);
    case NUE_MMI(pextlb, two);
    case NUE_MMI(ppacb, two);
    case NUE_MMI(pext5, one);
    case NUE_MMI(ppac5, one);
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp::mmi
