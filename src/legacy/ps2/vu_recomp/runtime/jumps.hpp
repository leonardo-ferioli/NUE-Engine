// Jumps through a register that a translation has no place for. Each is told once, and written beside the program's file when a port collects them (programs.hpp).
#pragma once

#include "nue_legacy/ps2/vu_recomp/code.hpp"

namespace nue::legacy::ps2::vu_recomp {

void unknown_jump(const TranslatedProgram& program, unsigned unit, uint32_t at, uint32_t target);

}  // namespace nue::legacy::ps2::vu_recomp
