// Which form of a floating point instruction runs where. The same word is a single or a double operation by FPSCR.PR, and a move of one register or of a pair by FPSCR.SZ; programs change both in the middle of a
// function (`fschg`, `lds Rm,fpscr`). Where the mode is known the emitter writes one form, elsewhere a test.
#pragma once

#include "analyse/analysis.hpp"

namespace nue::legacy::sh::recomp {

// Fills GuestFunction::modes. The tool calls it after analyse(), for programs of the SH-4. What it cannot follow stays unknown, which is always right.
void follow_modes(const Program& program, const Config& config, Analysis& analysis);

}  // namespace nue::legacy::sh::recomp
