// The sixteen conditions of jcc, setcc and cmovcc over the flags of the context (emitter.h). Flags are 0 or 1 each.
#include "emitter.h"

namespace nue::x64recomp {

const char* condition_of(ZydisMnemonic mnemonic) {
#define NUE_CONDITION(cc, text) case ZYDIS_MNEMONIC_J##cc: case ZYDIS_MNEMONIC_SET##cc: case ZYDIS_MNEMONIC_CMOV##cc: return text;
    switch (mnemonic) {
    NUE_CONDITION(O, "c.of")
    NUE_CONDITION(NO, "!c.of")
    NUE_CONDITION(B, "c.cf")
    NUE_CONDITION(NB, "!c.cf")
    NUE_CONDITION(Z, "c.zf")
    NUE_CONDITION(NZ, "!c.zf")
    NUE_CONDITION(BE, "(c.cf | c.zf)")
    NUE_CONDITION(NBE, "!(c.cf | c.zf)")
    NUE_CONDITION(S, "c.sf")
    NUE_CONDITION(NS, "!c.sf")
    NUE_CONDITION(P, "c.pf")
    NUE_CONDITION(NP, "!c.pf")
    NUE_CONDITION(L, "(c.sf != c.of)")
    NUE_CONDITION(NL, "(c.sf == c.of)")
    NUE_CONDITION(LE, "(c.zf || c.sf != c.of)")
    NUE_CONDITION(NLE, "(!c.zf && c.sf == c.of)")
    default: return nullptr;
    }
#undef NUE_CONDITION
}

}  // namespace nue::x64recomp
