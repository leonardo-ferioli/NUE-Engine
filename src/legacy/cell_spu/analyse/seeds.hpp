// Functions that no call in the program names, and the places of code whose address the program makes.
#pragma once
#include "analyse/explore.hpp"
#include "analyse/values.hpp"

namespace nue::legacy::cell_spu::tool {

// Whether what begins here makes a stack frame: it stores the link register where the ABI puts it, `stqd $0, 16($1)`, before anything branches.
bool makes_frame(const Unit& unit, uint32_t address);
// The numbers the code makes that are addresses of words of the program: `ila`, or a number put together with `iohl` or a sum.
std::set<uint32_t> made_addresses(const Unit& unit, const Flows& flows);
// Stores to an address that is a number: from the instruction to the quadword.
std::map<uint32_t, uint32_t> known_stores(const Unit& unit, const Flows& flows);
// Functions among the addresses in `made` and among the words of data, and labels among those in `made`. True: one was found.
bool find_pointed(Unit& unit, Explorer& explorer, const std::set<uint32_t>& made);

}  // namespace nue::legacy::cell_spu::tool
