// A program while it runs: what the functions that execute one half of an instruction are given (upper.cpp, lower.cpp). The loop is flow.cpp's.
#pragma once

#include "nue_legacy/ps2/vu/timing.hpp"

namespace nue::legacy::ps2::vu {

struct Core {
    static constexpr uint32_t kNoKick = ~0u;

    VuRegisters& r;
    DataMemory data;
    Timing time;
    unsigned unit;
    uint32_t top, itop;
    uint32_t code_bytes;                                         // of the code memory, a power of two
    uint32_t at = 0;                                             // byte address of this pair
    uint32_t after = 0;                                          // of the one that is executed next, whatever this one does: the slot of a branch, or, in a slot, where the branch went
    uint32_t target = 0;                                         // of the one after that: a branch sets it
    uint32_t kick = kNoKick;                                     // XGKICK was executed for this quadword, and its packet has not begun
};

using Execute = void (*)(Core& c, const Instruction& i);
// Null: there is nothing to do.
Execute upper_function(const Instruction& i);
Execute lower_function(const Instruction& i);

}  // namespace nue::legacy::ps2::vu
