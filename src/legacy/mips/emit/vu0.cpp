#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

// Not written yet: every instruction of this group is reported as a problem.
bool emit_vu0(Unit&, const Instruction&) { return false; }
bool condition_vu0(Unit&, const Instruction&, std::string*) { return false; }

}  // namespace nue::legacy::mips::recomp
