// The bytes that the translation is made from (Analysis::used). When a program arrives in memory they say which one it is, so what a program changes while it runs must not be among them.
#pragma once

#include "analyse/literals.hpp"

namespace nue::legacy::sh::recomp::discovery {

// By section: instructions with their slots, literals taken as constants, entries of jump tables; not what the program or the configuration calls ignored. Joined where they touch.
std::vector<std::vector<ProgramRange>> used_bytes(const Discovery& d, const Analysis& analysis);

}  // namespace nue::legacy::sh::recomp::discovery
