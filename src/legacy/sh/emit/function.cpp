#include "emit/groups.hpp"

namespace nue::legacy::sh::recomp {

void translate(Unit& unit, const Instruction& i) {
    if (!i.valid()) { unit.problem(i, "not an instruction of this processor"); return; }
    using Emit = bool (*)(Unit&, const Instruction&);
    static constexpr Emit groups[] = {emit_integer, emit_memory, emit_system, emit_fpu, emit_vector};
    for (Emit emit : groups) if (emit(unit, i)) return;
    unit.problem(i, "no translation for " + i.text());
    if (unit.config.allow_unresolved) unit.line("SH_UNIMPLEMENTED(0x%08Xu, \"%s\");", i.address, i.text().c_str());
}

}  // namespace nue::legacy::sh::recomp
