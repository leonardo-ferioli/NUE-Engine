// Which bytes of the code memory belong to a program: what the translator reads, and what a translation is known by (VectorUnit::Native).
#pragma once

#include <cstdint>
#include <span>

namespace nue::legacy::ps2::vu {

struct Reach {
    uint32_t begin = 0, bytes = 0;
    bool everything = false;                                     // a jump through a register goes somewhere that the program does not say: the whole memory
};
// From the first instruction that can be executed to the last one, when a program is started at byte address `start`. A jump through a register is taken for a return to the calls (BAL) that the program makes; without a
// call, and for JALR, nothing is known.
Reach reachable(std::span<const uint8_t> code, uint32_t start);

}  // namespace nue::legacy::ps2::vu
