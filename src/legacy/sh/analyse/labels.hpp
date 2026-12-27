// Where functions can be entered, and whether they are found there. A processor that comes back to an address has nothing but the address: the run time takes the last function of the section that begins at or before
// it (FunctionTable::containing), so that one must have the label.
#pragma once

#include "analyse/seeds.hpp"

namespace nue::legacy::sh::recomp::discovery {

// The labels that a function has by itself: targets of its jumps, what comes after its calls, `sleep`, `trapa`, writes of SR and (SH-4) `pref`, and places that one of its blocks falls into the middle of another at.
std::set<uint32_t> labels_of(const SectionMap& map, const Walk& walk);

// Gives every label to the function that has to have it (Section::asked). Where that one does not have the code, the code becomes a function of its own; true then, and there is something to follow.
bool split(Discovery& d);

// Every label of the result, looked for as the run time does it. One that would not be found is a problem.
void check_labels(const Analysis& analysis, Problems& problems);

// Loops that only look at memory: GuestFunction::idle and idle_if (labels_idle.cpp).
void find_idle(const SectionMap& map, const Walk& walk, GuestFunction* f);

}  // namespace nue::legacy::sh::recomp::discovery
