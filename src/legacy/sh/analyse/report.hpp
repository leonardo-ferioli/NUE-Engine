// What the analysis has to say about itself: how much of each section it knows. write_analysis (analysis.hpp) is in report.cpp too.
#pragma once

#include "analyse/seeds.hpp"

namespace nue::legacy::sh::recomp::discovery {

// Every byte once: code before literals before tables. Reads the roles, which analyse() has made new from the functions that are left.
std::vector<Analysis::Coverage> coverage_of(const Discovery& d);

}  // namespace nue::legacy::sh::recomp::discovery
