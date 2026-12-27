#include "emit/groups.hpp"

namespace nue::legacy::mips::recomp {

// Not written yet: every instruction of this group is reported as a problem.
bool emit_integer(Unit&, const Instruction&) { return false; }
bool condition_integer(Unit&, const Instruction&, std::string*) { return false; }

}  // namespace nue::legacy::mips::recomp
