#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

void translate(Unit& unit, const Instruction& i) {
    if (!i.valid) { unit.problem(i, "not an instruction of this processor"); return; }
    if (i.nop()) return;
    using Emit = bool (*)(Unit&, const Instruction&);
    static constexpr Emit groups[] = {emit_integer, emit_muldiv, emit_memory, emit_system, emit_gte, emit_fpu_vr4300, emit_fpu_allegrex, emit_fpu_r5900, emit_r5900, emit_mmi, emit_vu0, emit_allegrex, emit_vfpu};
    for (Emit emit : groups) if (emit(unit, i)) return;
    unit.problem(i, "no translation for " + i.text());
    if (unit.config.allow_unresolved) unit.line("MIPS_UNIMPLEMENTED(0x%08Xu, \"%s\");", i.address, i.text().c_str());
}

}  // namespace nue::legacy::mips::recomp
