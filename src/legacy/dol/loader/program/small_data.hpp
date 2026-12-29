// Where the small data of a program lies: r2 and r13, which the code of its start sets and nothing changes afterwards.
#pragma once
#include "nue_legacy/ppc/program.hpp"

namespace nue::legacy::dol::loader {

struct Bases { uint32_t r2 = 0, r13 = 0; };     // both, or neither
Bases small_data_bases(const ppc::Program& program);

}  // namespace nue::legacy::dol::loader
