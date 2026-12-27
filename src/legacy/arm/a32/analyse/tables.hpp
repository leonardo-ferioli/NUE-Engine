// Jumps that are computed: from what goes to pc, as an expression, to the places that it can be. No compiler's idiom is written down here. The jump depends on one value
// that is not constant, the index; the comparison before it left a range for that value; and the expression is worked out for each number of the range, with the loads
// done in the file. Tables of addresses, of offsets, of bytes, halfwords and words, signed or not, one behind the other, and jumps into rows of branches are the same.
#pragma once
#include "a32/analyse/state.hpp"

namespace nue::legacy::arm::tool::a32 {

struct Table {
    std::vector<uint32_t> targets;      // keys, in the order of the table. A number that leads nowhere is left out
    Reads reads;                        // the words of the table
    bool counted = true;                // a comparison says how long it is, or its end is visible. Otherwise it was read for as long as it makes sense
    bool pointers = false;              // whole addresses, which may be those of functions. False: offsets, or code that is jumped into
    uint32_t holes = 0;                 // numbers in the range that lead nowhere
    uint32_t first() const { return reads.empty() ? kUnknown : reads.begin()->first; }
};

// An address that this instruction writes into pc, as a key: which state it is in depends on the instruction and on the processor.
uint32_t key_of(const Instr& i, Isa isa, uint32_t address);
bool leads_to_code(const Image& image, uint32_t key);

std::optional<Table> find_table(const Machine& m, const State& s, const Instr& i, Value to);

}  // namespace nue::legacy::arm::tool::a32
