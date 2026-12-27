// Where the functions of a program begin and end, where its switches go, and what in it is constant. README.md says how.
#pragma once
#include "recomp/unit.hpp"

#include <string>
#include <vector>

namespace nue::legacy::ppc::tool {

// Fills Unit::functions, jump_tables, gqr_known and pipe_stores, from the program and the options. The notes say what could not be followed, which is no problem for the
// translation: code runs slower there, or stops with its address where nobody knew of it. find_functions() (recomp/unit.hpp) does the same and prints them.
std::vector<std::string> analyse(Unit& unit);

}  // namespace nue::legacy::ppc::tool
