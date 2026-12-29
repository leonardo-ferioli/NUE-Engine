// The steps of find_functions(), in the order in which it takes them.
#pragma once
#include "recomp/unit.hpp"

namespace nue::legacy::cell_spu::tool {

// Code -> functions: every instruction to one of the starts, and who calls whom. `loose`: places that something leads to, which are functions only when nothing else reaches them.
void divide(Unit& unit, std::set<uint32_t> starts, const std::set<uint32_t>& loose);
// The places where a function can be entered besides its start. `made`: addresses that the program makes, or that the configuration names.
void find_entries(Unit& unit, const std::set<uint32_t>& made);
void find_circles(Unit& unit);                  // Function::circle
void find_extent(Unit& unit);                   // Unit::begin, end
void check(Unit& unit);                         // problems and notes about what was found
void check_stores(Unit& unit, const std::map<uint32_t, uint32_t>& stores);          // known_stores(): those into the image itself

}  // namespace nue::legacy::cell_spu::tool
