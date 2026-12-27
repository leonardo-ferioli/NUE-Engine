// MMI1 (function 0x28): sizes, equality, minimum, add and subtract kept inside the unsigned numbers, interleave the upper halves, the shift over two registers.
#include "emit/mmi.hpp"

namespace nue::legacy::mips::recomp::mmi {

bool emit_mmi_1(Unit& u, const Instruction& i) {
    switch (i.id) {
    case NUE_MMI(pabsw, one);
    case NUE_MMI(pceqw, two);
    case NUE_MMI(pminw, two);
    case NUE_MMI(padsbh, two);
    case NUE_MMI(pabsh, one);
    case NUE_MMI(pceqh, two);
    case NUE_MMI(pminh, two);
    case NUE_MMI(pceqb, two);
    case NUE_MMI(padduw, two);
    case NUE_MMI(psubuw, two);
    case NUE_MMI(pextuw, two);
    case NUE_MMI(padduh, two);
    case NUE_MMI(psubuh, two);
    case NUE_MMI(pextuh, two);
    case NUE_MMI(psubub, two);
    case NUE_MMI(pextub, two);
    // With $0 this is the way to copy 128 bits that some compilers use
    case RABBITIZER_INSTR_ID_r5900_paddub: return i.rt() ? two(u, i, "paddub") : result(u, i, whole(i.rs()));
    case RABBITIZER_INSTR_ID_r5900_qfsrv: return result(u, i, "ops::mmi::qfsrv(" + whole(i.rs()) + ", " + whole(i.rt()) + ", ctx.sa)");
    default: return false;
    }
}

}  // namespace nue::legacy::mips::recomp::mmi
