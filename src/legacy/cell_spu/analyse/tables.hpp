// Branches to a register: which places they go to.
#pragma once
#include "analyse/explore.hpp"
#include "analyse/values.hpp"

namespace nue::legacy::cell_spu::tool {

// The labels of the table that `v` is an entry of, as far as they look like some. `most`: more than so many are not read.
std::vector<uint32_t> read_labels(const Unit& unit, Explorer& explorer, uint32_t branch, uint32_t table, uint32_t base, uint32_t step, uint32_t most);
// Works out the targets of every branch to a register that has none yet, or one that may not be the only one, and follows them. True: something was found.
bool find_targets(Unit& unit, Explorer& explorer, const Flows& flows);
// What the configuration says about them. Done first: it is certain.
void take_tables(Unit& unit, Explorer& explorer);

}  // namespace nue::legacy::cell_spu::tool
