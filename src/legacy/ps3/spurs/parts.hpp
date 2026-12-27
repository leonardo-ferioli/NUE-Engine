// The part of this module that another package writes. spurs.cpp calls it when SPURS is created.
#pragma once
#include "nue_legacy/ps3/spurs/spurs.hpp"

namespace nue::legacy::ps3 {

void add_spurs_jobs(Runtime& runtime, Spus& spus);               // jobs/    job chains of cellSpurs, cellSpursJq

}  // namespace nue::legacy::ps3
