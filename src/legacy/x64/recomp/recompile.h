// The whole tool as a function: read, analyse, emit, report. main.cpp calls it; so do the tests that recompile what they made.
#pragma once
#include "config.h"

namespace nue::x64recomp {

int recompile(const Config& config);          // the exit code: 0 done, 1 there are problems (printed) or nothing could be read or written

}  // namespace nue::x64recomp
