// Loads and stores of one value: how many bytes, and from which fields the address comes.
#pragma once
#include "isa/isa.hpp"

namespace nue::legacy::ppc::tool::analysis {

struct Access {
    enum Offset : uint8_t { None, D, Ds, Pair, Indexed };       // None: the instruction is no such load or store
    Offset offset = None;
    uint8_t bytes = 0;          // of a quantised pair: the most it can be
    bool store = false, update = false;
    bool general = false;       // the value is in a general register
    bool sign = false;          // a load that extends the sign
};
const Access* access(Op op);    // null: none
int32_t offset_of(const Insn& i, const Access& a);      // of the forms with a displacement

}  // namespace nue::legacy::ppc::tool::analysis
