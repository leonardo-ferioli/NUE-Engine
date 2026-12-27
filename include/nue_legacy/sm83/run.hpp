// The loop that runs a program of the Game Boy: generated code where there is some, the interpreter where there is none. A console calls run() for one frame, or up to any time it likes: the state at a time does
// not depend on where the run was cut.
#pragma once

#include "nue_legacy/sm83/program.hpp"

namespace nue::legacy::sm83 {

// Until c.now is `until` or a few cycles after it (an instruction is never cut).
void run(Context& c, uint64_t until);

// One instruction by the interpreter, at c.pc, whatever is translated. Neither interrupts nor sleep: that is the loop's.
void step(Context& c);

}  // namespace nue::legacy::sm83
