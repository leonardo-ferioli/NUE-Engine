// The four instructions that are not IEEE arithmetic. Their meaning, an integer model of the chip, is in ops/vector.hpp; with FPSCR.PR set they do nothing, which the operation asks when it runs: beside its work that is
// nothing, and code that needs these runs with singles.
#include "emit/groups.hpp"

namespace nue::legacy::sh::recomp {

bool emit_vector(Unit& unit, const Instruction& i) {
    switch (i.op) {
        // The fields are numbers of vectors and pairs, the operations take the first register.
        case Op::fipr: unit.line("SH_FIPR(%u, %u);", 4u * i.n, 4u * i.m); break;
        case Op::ftrv: unit.line("SH_FTRV(%u);", 4u * i.n); break;
        case Op::fsca: unit.line("ops::vector::fsca(ctx, %u);", 2u * i.n); break;
        case Op::fsrra: unit.line("ops::vector::fsrra(ctx, %u);", unsigned(i.n)); break;
        default: return false;
    }
    return true;
}

}  // namespace nue::legacy::sh::recomp
