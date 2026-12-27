#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

// Not written yet: every instruction of this group is reported as a problem.
bool emit_vfpu(Unit&, const Instruction&) { return false; }
bool condition_vfpu(Unit&, const Instruction&, std::string*) { return false; }

}  // namespace nue::legacy::mips::recomp
