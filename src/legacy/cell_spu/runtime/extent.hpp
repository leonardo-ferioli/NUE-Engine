// How far a piece of code reaches that nobody has translated, and how it is known again.
#pragma once
#include "runtime/registry.hpp"

#include <cstdint>
#include <vector>

namespace nue::legacy::cell_spu {

struct Extent {
    uint32_t address = 0, bytes = 0;
    bool covers(uint32_t pc) const { return pc - address < bytes; }
};

// The code around a place that a program can come to from there without a branch to a register, and what lies in between: at least the word at that place.
struct UnknownCode {
    Extent extent;
    std::vector<Extent> runs;                                           // the instructions in it: what is between them may be data that the program changes
    uint64_t identity(const uint8_t* ls) const;                         // a hash of the instructions as they are now. The same for the same code from one run of a game to the next
};
// Where `known` has a function, it ends.
UnknownCode unknown_code(const uint8_t* ls, uint32_t pc, const Place& known);

}  // namespace nue::legacy::cell_spu
